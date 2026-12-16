#!/bin/sh
# on a Mac: list the layouts and write Apple's transcripts into OUT
set -e
OUT=${1:-out}; mkdir -p "$OUT"
cd "$(dirname "$0")"
clang -O1 -Wall kbprobe.c -framework Carbon -framework CoreFoundation -o "$OUT/kbprobe"
"$OUT/kbprobe" list | tee "$OUT/layouts.txt"
for id in ABC US USExtended British German French Romanian Spanish Italian; do
	for kbd in 40 41; do
		"$OUT/kbprobe" dump com.apple.keylayout.$id $kbd > "$OUT/apple-$id-$kbd.txt" 2> "$OUT/apple-$id-$kbd.err" || true
	done
done
wc -l "$OUT"/apple-*.txt
