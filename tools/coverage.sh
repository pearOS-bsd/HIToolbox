#!/bin/sh
# How much of what others import from HIToolbox our build exports.  sh tools/coverage.sh OURS(Mach-O) [--missing]
D="$(cd "$(dirname "$0")/.." && pwd)"
NM="${NM:-$(command -v llvm-nm || command -v nm)}"
ours="$(mktemp)"; all="$(mktemp)"
"$NM" -gU "${1:?Mach-O of our HIToolbox}" | awk '{print $NF}' | sort -u > "$ours"
for f in "$D"/symbols/*.txt; do
	n=$(grep -vc '^#' "$f")
	have=$(grep -v '^#' "$f" | sort | comm -12 - "$ours" | wc -l)
	echo "$(basename "$f" .txt): $((have)) of $((n))"
	grep -v '^#' "$f" >> "$all"
done
echo "all together: $(sort -u "$all" | comm -12 - "$ours" | wc -l | tr -d ' ') of $(sort -u "$all" | wc -l | tr -d ' ')"
[ "$2" = --missing ] && sort -u "$all" | comm -23 - "$ours"
rm -f "$ours" "$all"
