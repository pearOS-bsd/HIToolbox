#!/bin/sh
# our .keylayout files answer like Apple's transcripts (our reading of the format) with one intentional difference, --pear: the pear (U+E9EA)
# where the Mac gives U+F8FF; exit 1 on any other difference, or when one of them still types U+F8FF
cd "$(dirname "$0")/.." || exit 2
st=0
for n in ABC US Romanian German; do
	printf '%s: ' $n; python3 tools/keylayout.py diff test/apple/$n.txt layouts/$n.keylayout --pear || st=1
	if python3 tools/keylayout.py eval layouts/$n.keylayout | grep -q 'U+F8FF'; then echo "$n still types U+F8FF"; st=1; fi
done
exit $st
