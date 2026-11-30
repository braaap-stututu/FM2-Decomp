"""Steam Deck: find the lifted function(s) behind a symptom, by halving FM2_LIFT_ENABLE sets of a kept build.
   python3 -I bisect.py <fm2.exe> <addresses file> <test> [arg]
<addresses file>: one hex address per line, e.g. the kept set:
   grep -oh 'lifted_[0-9A-F]*' out/lift/lift_*.cpp | sed 's/lifted_//' | sort -u
<test>: 'racestart <seconds>' = bad when the race starts at or after that many seconds (29 Nov: 19, which found
82774DA0, loading 26 s instead of 13 s). Both halves are tested at each step, so several culprits are all found;
a step where neither half is bad on its own prints INTERACTION. One step = one game run (~1 min for racestart).
'boot <seconds>:<frames>' = a check run (FM2_DECOMP_CHECK=lift, use build/deck-tu-lift) on the title screen is bad when
it has drawn fewer than that many frames after that many seconds (30 Nov: a check build stuck at frame 501)."""
import os, re, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
exe, listfile, test, arg = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else None
tmp = tempfile.mkdtemp(prefix='fm2bisect-')
def bad(addrs, tag):
    f = os.path.join(tmp, tag + '.txt')
    open(f, 'w').write('\n'.join(addrs) + '\n')
    env = dict(os.environ, FM2_LIFT_ENABLE='Z:' + f.replace('/', '\\'))
    if test == 'racestart':
        out = subprocess.run([os.path.join(HERE, 'racestart.sh'), exe], env=env, capture_output=True, text=True).stdout
        m = re.search(r'race start (\d+|None)', out); t = m.group(1) if m else 'None'
        b = t == 'None' or int(t) >= int(arg or 19)
        print('%-16s n=%-5d race start %s -> %s' % (tag, len(addrs), t, 'BAD' if b else 'ok'), flush=True)
        return b
    if test == 'boot':
        secs, frames = (arg or '40:2000').split(':')
        env['FM2_DECOMP_CHECK'] = 'lift'
        out = subprocess.run([os.path.join(HERE, 'route.sh'), exe, secs, 'none'], env=env, capture_output=True, text=True).stdout
        got = [int(x) for x in re.findall(r'"frame": (\d+)', out)]
        n = got[-1] if got else 0
        b = n < int(frames)
        print('%-16s n=%-5d frame %d at %s s -> %s' % (tag, len(addrs), n, secs, 'BAD' if b else 'ok'), flush=True)
        return b
    sys.exit('unknown test ' + test)
found = []
def rec(addrs, tag):
    if len(addrs) == 1:
        found.append(addrs[0]); print('CULPRIT', addrs[0], flush=True); return
    h = len(addrs) // 2
    ba, bb = bad(addrs[:h], tag + 'a'), bad(addrs[h:], tag + 'b')
    if ba: rec(addrs[:h], tag + 'a')
    if bb: rec(addrs[h:], tag + 'b')
    if not ba and not bb:
        found.append('interaction:' + tag); print('INTERACTION in', tag, len(addrs), flush=True)
addrs = open(listfile).read().split()
if bad(addrs, 'all'): rec(addrs, 'x')
else: print('the whole set is fine')
print('found', found)
