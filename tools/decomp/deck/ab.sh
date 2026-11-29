#!/bin/bash
# Steam Deck: interleaved frame-rate rounds of two builds on the AI race (720p, 2x MSAA, uncapped).
#   ab.sh <rounds> <a.exe> <b.exe> [seconds measured, default 120]
# Per run: frames drawn from 30 s after the race starts, for the given seconds, as fps. The race start is the first
# second the frame rate drops below 200 after the loading screen (which runs at ~350 fps); a fixed window from boot
# is not fair, since loading time differs between builds (the 29 Nov kept build loads ~10 s longer, which made a
# 60-180 s window look 2.5% slower). The order alternates each round (A B, B A, ...).
set -u
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
N=$1; A=$2; B=$3; SECS=${4:-120}
one() { # <label> <exe>
  ROUTE_STEP=1 "$HERE/route.sh" "$2" $((SECS + 90)) none --racenow=race=0,ai=1 2>&1 | python3 -I -c '
import sys, json, re
label, secs = sys.argv[1], int(sys.argv[2]); f = {}; fps = {}; crash = 0
for l in sys.stdin:
    m = re.match(r"(\d+) s: (\{.*\})", l)
    if m:
        j = json.loads(m.group(2)); t = int(m.group(1)); f[t] = j.get("frame"); fps[t] = j.get("fps") or 0
    if "CRASH" in l: crash += 1
load = [t for t in sorted(fps) if fps[t] >= 200]
start = next((t for t in sorted(fps) if load and t > load[0] and fps[t] < 200), None)
a = None if start is None else start + 30
if a is None or f.get(a) is None or f.get(a + secs) is None: print(label, "no frame counter", "crash" if crash else "")
else: print("%s %.1f fps (frames %d, race start %d s)%s" % (label, (f[a + secs] - f[a]) / float(secs), f[a + secs] - f[a], start, " CRASH" if crash else ""))
' "$1" "$SECS"
}
for r in $(seq 1 "$N"); do
  if [ $((r % 2)) = 1 ]; then one A "$A"; one B "$B"; else one B "$B"; one A "$A"; fi
done
