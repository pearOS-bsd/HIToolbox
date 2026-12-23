#!/bin/sh
# On a Mac: no keyboard layout of Apple types U+E9EA (the code point of the pear of pearOS) in any modifier or dead key state.
# usage: pear-free.sh KBPROBE
KB=$1
T=$(mktemp -d)
"$KB" list | awk -F'\t' '$1 ~ /^com\.apple\.keylayout\./ && $4 != "uchr=-1" {print $1}' > "$T/ids"
n=0; bad=0; apple=0
while read -r id; do
	"$KB" dump "$id" 40 > "$T/t" 2>/dev/null || continue
	n=$((n+1))
	grep -q 'U+E9EA' "$T/t" && { echo "$id types U+E9EA"; bad=$((bad+1)); }
	grep -q 'U+F8FF' "$T/t" && apple=$((apple+1))
done < "$T/ids"
rm -r "$T"
echo "$n layouts of Apple: $bad type U+E9EA, $apple type U+F8FF"
[ $bad -eq 0 ] && [ $n -gt 0 ]
