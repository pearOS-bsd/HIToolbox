#!/bin/sh
# our .keylayout files answer like Apple's transcripts (our reading of the format); exit 1 on any difference
cd "$(dirname "$0")/.." || exit 2
st=0
for n in ABC US Romanian German; do
	printf '%s: ' $n; python3 tools/keylayout.py diff layouts/$n.keylayout test/apple/$n.txt || st=1
done
exit $st
