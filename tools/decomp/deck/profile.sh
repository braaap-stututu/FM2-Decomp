#!/bin/bash
# Steam Deck: perf profile of one build on the AI race, summed per function (guest functions by address).
#   profile.sh <fm2.exe> <out prefix> [start s, default 0] [seconds, default 30]
# -> <prefix>.data (perf) and <prefix>.tsv (samples, function). Compare two builds with profile_cmp.py. The game's
# code maps at its image base (0x140001000); llvm-symbolizer resolves it through fm2.pdb (in the regpu distrobox).
set -u
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
EXE="$(readlink -f "$1")"; OUT=$2; START=${3:-0}; SECS=${4:-30}
"$HERE/route.sh" "$EXE" $((START + SECS + 15)) none --racenow=race=0,ai=1 > "$OUT.route.log" 2>&1 &
R=$!
for i in $(seq 1 100); do P=$(pgrep -x fm2.exe | head -1); [ -n "$P" ] && break; sleep 0.1; done
sleep "$START"
perf record -F 1999 -p "$P" -o "$OUT.data" -- sleep "$SECS" 2>&1 | tail -1
wait $R
python3 -I - "$OUT.data" "$EXE" "$OUT.tsv" <<'PY'
import sys, subprocess, collections, json
data, exe, out = sys.argv[1:4]
ips = collections.Counter(); total = 0
p = subprocess.Popen(['perf', 'script', '-i', data, '-F', 'ip'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
for l in p.stdout:
    l = l.strip()
    if l:
        total += 1; a = int(l, 16)
        if 0x140000000 <= a < 0x142000000: ips[a] += 1
keys = sorted(ips)
r = subprocess.run(['distrobox', 'enter', 'regpu', '--', 'llvm-symbolizer', '--obj=' + exe, '--functions=linkage', '--no-inlines',
    '--output-style=JSON'], input='\n'.join('0x%x' % k for k in keys), capture_output=True, text=True)
fn = collections.Counter()
for k, line in zip(keys, [x for x in r.stdout.splitlines() if x.startswith('{')]):
    j = json.loads(line); fn[j['Symbol'][0]['FunctionName'] if j.get('Symbol') else '?'] += ips[k]
with open(out, 'w') as f:
    f.write('#total\t%d\t%d\n' % (total, sum(ips.values())))
    for s, c in fn.most_common(): f.write('%d\t%s\n' % (c, s))
print(out, 'samples', total, 'in the exe', sum(ips.values()))
PY
