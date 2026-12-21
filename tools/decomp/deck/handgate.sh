#!/bin/bash
# The handling gate (8 Dec): race=0 with 8 AI cars, each run's car dynamics tracked 45 s from 50 s after launch
# (handtrace.py track), then the field's mean speed over race clock 34-76 s per run, kept against plain.
# Races aren't deterministic: 17 plain runs (to 21 Dec) span 59.20-59.57 m/s (mean 59.42, sd 0.11), kept runs 59.04-59.84
# (sd ~0.18). One race says nothing about a set: give at least 4 runs; the mean of them is what's judged (59.15-59.70).
# For a finer question interleave the builds, 8 races each, and compare the arms (docs/decomp-status.md, 21 Dec).
#   handgate.sh <out dir> <exe>:<name> ...      e.g. handgate.sh ~/fm2-round-state/handtrace build/deck-tu-kept/fm2.exe:k75a
D="$(cd "$(dirname "$(readlink -f "$0")")/../../.." && pwd)"; cd "$D"
OUT=$1; shift; mkdir -p "$OUT"
for run in "$@"; do
  exe=${run%%:*}; name=${run##*:}
  tools/decomp/deck/route.sh "$exe" 120 ht --racenow=race=0,ai=1 > "$OUT/route_$name.log" 2>&1 &
  sleep 50
  python3 -I tools/decomp/deck/handtrace.py track "$OUT/tr_$name.json" 45 0.25 > "$OUT/tr_$name.txt" 2>&1
  wait
  python3 -I - "$OUT/tr_$name.json" "$name" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
sp = [sum(x * x for x in s[4:7]) ** 0.5 for c in d['cars'] for s in d['tracks'][c] if 34 <= s[0] <= 76]
print('%s: %d cars, field mean speed %.2f m/s (clock 34-76 s, %d samples)' % (sys.argv[2], len(d['cars']),
      sum(sp) / max(len(sp), 1), len(sp)))
PY
done
python3 -I - $(for run in "$@"; do echo "$OUT/tr_${run##*:}.json"; done) <<'PY'
import json, sys
v = []
for f in sys.argv[1:]:
    try:
        d = json.load(open(f))
        sp = [sum(x * x for x in s[4:7]) ** 0.5 for c in d['cars'] for s in d['tracks'][c] if 34 <= s[0] <= 76]
        v.append(sum(sp) / len(sp))
    except (OSError, ValueError, ZeroDivisionError):
        print('%s: no usable track -> SUSPECT' % f)
if v:
    m = sum(v) / len(v)
    print('mean of %d runs %.2f m/s -> %s' % (len(v), m, 'too few runs to judge (4 or more)' if len(v) < 4 else
          'ok' if 59.15 <= m <= 59.70 else 'SUSPECT'))
PY
# the sorted per-car profile against the plain runs' band (handtrace.py profile): ranks outside it flagged
PL=$(ls "$OUT"/tr_plain*.json 2>/dev/null)
[ -n "$PL" ] && python3 -I tools/decomp/deck/handtrace.py profile $PL -- $(for run in "$@"; do echo "$OUT/tr_${run##*:}.json"; done) | tail -n +2
