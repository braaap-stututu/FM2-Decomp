#!/bin/bash
# Steam Deck: one lifted check run (build/deck-tu-lift, FM2_DECOMP_CHECK=lift); its out/lift_check.tsv is copied to
# this worktree's out/check_<name>.tsv.    check.sh <seconds> <name> [fm2 args]
set -u
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"; D="$(cd "$HERE/../../.." && pwd)"
R="${FM2_RUNNER:-$D/../FM2-ReGPU}/out/run"; SECS=$1; NAME=$2; shift 2
rm -f "$R/out/lift_check.tsv"
FM2_DECOMP_CHECK=lift "$HERE/route.sh" "${FM2_CHECK_EXE:-$D/build/deck-tu-lift/fm2.exe}" "$SECS" none "$@" | grep -v "large read"
cp "$R/out/lift_check.tsv" "$D/out/check_$NAME.tsv" && wc -l "$D/out/check_$NAME.tsv"
[ -f "$R/out/lift_fuzz.tsv" ] && [ -n "${FM2_LIFT_FUZZ:-}" ] && cp "$R/out/lift_fuzz.tsv" "$D/out/fuzz_$NAME.tsv"
[ -n "${FM2_LIFT_FUZZ:-}" ] && grep -a "altered state differs" "$R/fm2.log" > "$D/out/altered_$NAME.txt"
# every "differs" line (up to 3 a function, lift.cpp), for looking into what a function gets wrong
grep -a "differs" "$R/fm2.log" | cut -c1-300 > "$D/out/differs_$NAME.txt"
grep -iE "lift|differ|crash|fatal|exception" "$R/fm2.log" | cut -c1-200 | tail -12
