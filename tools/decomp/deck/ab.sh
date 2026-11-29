#!/bin/bash
# Steam Deck: interleaved frame-rate rounds of two builds on the AI race (720p, 2x MSAA, uncapped).
#   ab.sh <rounds> <a.exe> <b.exe> [seconds per run, default 180]
# Per run: frames drawn between 60 s and the end, as fps. The order alternates each round (A B, B A, ...).
set -u
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
N=$1; A=$2; B=$3; SECS=${4:-180}
one() { # <label> <exe>
  "$HERE/route.sh" "$2" "$SECS" none --racenow=race=0,ai=1 2>&1 | python3 -I -c '
import sys, json, re
label, secs = sys.argv[1], int(sys.argv[2]); f = {}; crash = 0
for l in sys.stdin:
    m = re.match(r"(\d+) s: (\{.*\})", l)
    if m: f[int(m.group(1))] = json.loads(m.group(2)).get("frame")
    if "CRASH" in l: crash += 1
if f.get(60) is None or f.get(secs) is None: print(label, "no frame counter", "crash" if crash else "")
else: print("%s %.1f fps (frames %d)%s" % (label, (f[secs] - f[60]) / (secs - 60.0), f[secs] - f[60], " CRASH" if crash else ""))
' "$1" "$SECS"
}
for r in $(seq 1 "$N"); do
  if [ $((r % 2)) = 1 ]; then one A "$A"; one B "$B"; else one B "$B"; one A "$A"; fi
done
