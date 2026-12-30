#!/bin/sh
# On a Mac: our HIToolbox against Apple's.  sh test/run.sh WORKDIR
#   1. tisprobe built against OUR library answers like the recorded Apple transcript (test/apple/tisprobe-vm.txt)
#   2. Apple's UCKeyTranslate answers for OUR uchr like for Apple's layouts (keylayout/test/apple)
# Changes the com.apple.HIToolbox preferences for the run and puts them back.
set -e
W="${1:?work directory}"; D="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$W"
sh "$D/build.sh" "$W/out"
V="$W/out/HIToolbox.framework/Versions/A"
# Apple's headers, our library instead of Carbon; the install name is redirected to the build
clang -w -arch x86_64 "$D/test/tisprobe.c" "$V/HIToolbox" -framework CoreFoundation -o "$W/tisprobe"
install_name_tool -change /System/Library/Frameworks/Carbon.framework/Versions/A/Frameworks/HIToolbox.framework/Versions/A/HIToolbox "$V/HIToolbox" "$W/tisprobe"
otool -L "$W/tisprobe"
clang -w "$D/keylayout/probe/kbprobe.c" -framework Carbon -framework CoreFoundation -o "$W/kbprobe"
had=no
if defaults export com.apple.HIToolbox "$W/before.plist"; then had=yes; fi
restore() { [ "$had" = yes ] && defaults import com.apple.HIToolbox "$W/before.plist"; true; }
trap restore EXIT
defaults delete com.apple.HIToolbox 2>/dev/null || true
defaults import com.apple.HIToolbox "$D/test/start.plist"
"$W/tisprobe" > "$W/ours.txt"
rc=0
# notifications arrive asynchronously: the changes themselves are compared line by line, the notifications by name (Apple's posts some twice)
for f in "$D/test/apple/tisprobe-vm.txt" "$W/ours.txt"; do
	n="$W/$(basename "$f")"
	grep -v '^  notification' "$f" > "$n.lines"
	grep '^  notification' "$f" | sort -u > "$n.notes"
done
diff "$W/tisprobe-vm.txt.lines" "$W/ours.txt.lines" && echo "TIS answers: same as Apple's ($(wc -l < "$W/ours.txt.lines") lines)" || rc=1
diff "$W/tisprobe-vm.txt.notes" "$W/ours.txt.notes" && echo "TIS notifications: same" || rc=1
for n in US ABC Romanian German; do
	"$W/kbprobe" uchr "$V/Resources/$n.uchr" > "$W/$n.txt"
	echo "uchr $n:"
	python3 "$D/keylayout/tools/keylayout.py" diff "$D/keylayout/test/apple/$n.txt" "$W/$n.txt" --pear || rc=1
done
exit $rc
