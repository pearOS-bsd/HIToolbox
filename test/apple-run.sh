#!/bin/sh
# Record Apple's answers (run on a Mac):  sh test/apple-run.sh OUTFILE
# Changes com.apple.HIToolbox for the run and puts the previous preferences back.
set -e
out="${1:?output file}"; D="$(cd "$(dirname "$0")" && pwd)"; T="$(mktemp -d)"
clang -w "$D/tisprobe.c" -framework Carbon -o "$T/tisprobe"
defaults export com.apple.HIToolbox "$T/before.plist"
# the same start for both sides: U.S. only, no history
defaults delete com.apple.HIToolbox
defaults import com.apple.HIToolbox "$D/start.plist"
"$T/tisprobe" > "$out" || { defaults import com.apple.HIToolbox "$T/before.plist"; exit 1; }
defaults import com.apple.HIToolbox "$T/before.plist"
