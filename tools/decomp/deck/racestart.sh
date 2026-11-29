#!/bin/bash
# Steam Deck: seconds from launch until the AI race starts (first second under 200 fps after the ~350 fps loading
# screen), for one build. A plain TU4 build starts at ~13 s.
#   racestart.sh <fm2.exe>          (env passes through: FM2_LIFT_ENABLE, FM2_DECOMP_OFF, ...)
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
ROUTE_STEP=1 "$HERE/route.sh" "$1" 45 none --racenow=race=0,ai=1 2>&1 | python3 -I -c '
import sys, re, json
fps = {}
for l in sys.stdin:
    m = re.match(r"(\d+) s: (\{.*\})", l)
    if m: fps[int(m.group(1))] = json.loads(m.group(2)).get("fps") or 0
load = [t for t in sorted(fps) if fps[t] >= 200]
print("race start", next((t for t in sorted(fps) if load and t > load[0] and fps[t] < 200), None))'
