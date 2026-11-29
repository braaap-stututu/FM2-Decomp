#!/bin/bash
# Steam Deck: run one build of this worktree for a fixed time, through the FM2-ReGPU worktree's Proton runner.
#   route.sh <fm2.exe> <seconds> <name> [fm2 args, e.g. --racenow=race=0,ai=1]
# Prints the frame counter every 10 s ("<t> s: {... frame ...}"), then quits the game. A coverage build writes
# out/<name>.tsv (FM2_COVERAGE_FILE). FM2_RUNNER = the worktree with tools/deck/run.sh (default ../FM2-ReGPU).
# ROUTE_STEP = seconds between frame-counter prints (default 10; ab.sh uses 1).
set -u
EXE="$(readlink -f "$1")"; SECS=$2; NAME=$3; shift 3
D="$(cd "$(dirname "$(readlink -f "$0")")/../../.." && pwd)"
R="${FM2_RUNNER:-$D/../FM2-ReGPU}"
CTL="$D/tools/fm2ctl.py"
cd "$R" || exit 1
pkill -x fm2.exe; sleep 1
(WINEDLLOVERRIDES="d3dcompiler_47=n" FM2_DEBUG=1 FM2_COVERAGE_FILE="Z:$(printf %s "$D/out/$NAME.tsv" | tr / '\\')" \
  FM2_EXE="$EXE" tools/deck/run.sh "$@" > out/run/proton.out 2>&1 &)
STEP=${ROUTE_STEP:-10}
for t in $(seq "$STEP" "$STEP" "$SECS"); do
  sleep "$STEP"; echo "$t s: $(python3 -I "$CTL" status 2>/dev/null)"
  [ "$t" -ge 30 ] && ! pgrep -x fm2.exe >/dev/null && break  # a tour that ended in QUIT, or a crash
done
python3 -I "$CTL" quit >/dev/null 2>&1
for i in $(seq 1 40); do pgrep -x fm2.exe >/dev/null || break; sleep 1; done; pkill -x fm2.exe
grep -E "title update|decomp|lift|CRASH|Fatal|coverage" out/run/fm2.log | cut -c1-170 | tail -15
[ -f "$D/out/$NAME.tsv" ] && wc -l "$D/out/$NAME.tsv"
exit 0
