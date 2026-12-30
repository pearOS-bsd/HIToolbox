#!/bin/sh
# HIToolbox.framework (Mach-O), built on a Mac:  sh build.sh OUTDIR
# So far the Text Input Sources and the core of the Carbon Event Manager, CGEvent conversion, secure input,
# TSM documents, menus as data and their key equivalents (docs/): NOT a replacement of Apple's yet (docs/SYMBOLS.md).
set -e
out="${1:?output directory}"; D="$(cd "$(dirname "$0")" && pwd)"
V="$out/HIToolbox.framework/Versions/A"
mkdir -p "$V/Resources"
clang ${ARCHS:--arch x86_64} -mmacosx-version-min=14.0 -O1 -Wall -Werror -dynamiclib "$D/src/tis/TextInputSources.c" "$D/src/events/CarbonEvents.c" "$D/src/menus/Menus.c" \
	"$D/src/events/CGEvents.c" "$D/src/events/SecureInput.c" "$D/src/tsm/TSM.c" \
	-framework CoreFoundation -framework CoreServices -framework CoreGraphics -framework ApplicationServices \
	-install_name /System/Library/Frameworks/Carbon.framework/Versions/A/Frameworks/HIToolbox.framework/Versions/A/HIToolbox \
	-compatibility_version 1 -current_version 1 -o "$V/HIToolbox"
cp "$D/src/tis/Layouts.plist" "$V/Resources/"
# our own layouts (with the pear); PEAR=no keeps Apple's U+F8FF, for the comparison with the Mac
for n in US ABC Romanian German; do
	src="$D/keylayout/layouts/$n.keylayout"
	python3 "$D/tools/uchr.py" "$src" "$V/Resources/$n.uchr"
done
ln -sfn A "$out/HIToolbox.framework/Versions/Current"
ln -sfn Versions/Current/HIToolbox "$out/HIToolbox.framework/HIToolbox"
ln -sfn Versions/Current/Resources "$out/HIToolbox.framework/Resources"
