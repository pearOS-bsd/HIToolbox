#!/bin/sh
# On a Mac: for every keyboard layout Apple has, write a .keylayout from Apple's answers (tools/keylayout.py gen), register it with
# Apple's TIS as a plain file in /Library/Keyboard Layouts, let Apple's UCKeyTranslate answer for it and compare with Apple's own layout.
# usage: [STEP=n] [ONLY="Apache Chickasaw"] all-layouts.sh KBPROBE WORKDIR     (STEP=6: every sixth layout, the CI default; STEP=1: all)      prints one line per layout and a total; exit 1 when a layout differs
# layouts whose uchr gives text AND leaves a dead state (Apple's UCKeyStateEntry has both; a .keylayout <when> has output or next, not both): reported, not counted as a failure
KNOWN="${KNOWN:-Tibetan-Wylie}"
KB=$1; W=$2; HERE=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$W/apple" "$W/gen" "$W/ours"
"$KB" list | awk -F'\t' '$1 ~ /^com\.apple\.keylayout\./ && $4 != "uchr=-1" {print $1}' > "$W/ids.txt.all"
if [ -n "$ONLY" ]; then   # ONLY: the names (without com.apple.keylayout.) to check, separated by blanks
	for o in $ONLY; do echo "com.apple.keylayout.$o"; done | grep -Fxf - "$W/ids.txt.all" > "$W/ids.txt"
else
	awk -v s="${STEP:-1}" '(NR - 1) % s == 0' "$W/ids.txt.all" > "$W/ids.txt"
fi
sudo mkdir -p "/Library/Keyboard Layouts"
n=0; bad=0; known=0; skipped=0; i=22000
while read -r id; do
	name=${id#com.apple.keylayout.}; safe=$(echo "$name" | tr -c 'A-Za-z0-9._-\n' '_')
	i=$((i+1))
	"$KB" dump "$id" 40 > "$W/apple/$safe.txt" 2>/dev/null || { skipped=$((skipped+1)); continue; }
	python3 "$HERE/tools/keylayout.py" gen "$W/apple/$safe.txt" "$name" -$i > "$W/gen/$safe.keylayout" || { echo "gen failed: $name"; bad=$((bad+1)); continue; }
	sudo cp "$W/gen/$safe.keylayout" "/Library/Keyboard Layouts/pear-$safe.keylayout"
	"$KB" register "/Library/Keyboard Layouts/pear-$safe.keylayout" > /dev/null 2>&1
	# a file that makes TIS crash in every process is taken out again and reported
	"$KB" list > /dev/null 2>&1 || { echo "TIS crashes with $name (generated $W/gen/$safe.keylayout)"; sudo rm -f "/Library/Keyboard Layouts/pear-$safe.keylayout"; cp "$W/gen/$safe.keylayout" "$W/crash-$safe.keylayout"; bad=$((bad+1)); rm -f "$W/gen/$safe.keylayout"; }
done < "$W/ids.txt"
"$KB" list > "$W/after.txt" 2>/dev/null
for f in "$W"/gen/*.keylayout; do
	safe=$(basename "$f" .keylayout)
	name=$(sed -n 's/.*<keyboard [^>]*name="\([^"]*\)".*/\1/p' "$f" | head -1)
	n=$((n+1))
	"$KB" dump "org.unknown.keylayout.$name" 40 > "$W/ours/$safe.txt" 2>/dev/null || { echo "$name: not loaded by TIS"; bad=$((bad+1)); continue; }
	r=$(python3 "$HERE/tools/keylayout.py" diff "$W/apple/$safe.txt" "$W/ours/$safe.txt") || {
		echo "$name: $(echo "$r" | tail -1)"; echo "$r" | head -6 | sed 's/^/    /'
		case " $KNOWN " in *" $name "*) echo "    (known: inexpressible in .keylayout)"; known=$((known+1));; *) bad=$((bad+1));; esac; continue; }
done
echo "layouts: $n generated, $bad differ or failed, $known known inexpressible, $skipped without uchr"
[ $bad -eq 0 ]
