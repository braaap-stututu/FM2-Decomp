"""Steam Deck: find the lifted function(s) behind a symptom, by halving FM2_LIFT_ENABLE sets of a kept build.
   python3 -I bisect.py <fm2.exe> <addresses file> <test> [arg]
<addresses file>: one hex address per line, e.g. the kept set:
   grep -oh 'lifted_[0-9A-F]*' out/lift/lift_*.cpp | sed 's/lifted_//' | sort -u
<test>: 'racestart <seconds>' = bad when the race starts at or after that many seconds (29 Nov: 19, which found
82774DA0, loading 26 s instead of 13 s). Both halves are tested at each step, so several culprits are all found;
a step where neither half is bad on its own prints INTERACTION. One step = one game run (~1 min for racestart).
'boot <seconds>:<frames>' = a check run (FM2_DECOMP_CHECK=lift, use build/deck-tu-lift) on the title screen is bad when
it has drawn fewer than that many frames after that many seconds (30 Nov: a check build stuck at frame 501).
'tourshot <tour file>:<profile>:<x0,y0,x1,y1>:<min>' = runs the tour (on a copy of that profile) until its first
WAIT:60 step, takes a screenshot, and is bad when the mean brightness of that box is under <min> (30 Nov: the vinyl
editor's shape not drawn in a kept build; door box 450,240,610,360, min 70; PIL from the regpu distrobox).
'racefreeze <seconds>:<frames>' = the kept build's --racenow AI race is bad when it has drawn fewer than that many
frames after that many seconds (1 Dec: frozen 13 s into the race; 40:4000).
'raceshot <seconds>:<x0,y0,x1,y1>:<max>' = a screenshot of that race that many seconds in is bad when the box is
brighter than <max> (1 Dec: white glows instead of car shadows; 32:480,640,800,710:50).
'racefps <t0>:<t1>:<frames>' = that race is bad when it draws more than that many frames from t0 to t1 s (1 Dec: a kept
build 10% faster than plain; 30:60:<plain + 4%>). 'raceslow <t0>:<t1>:<frames>' = bad when fewer."""
import os, re, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
exe, listfile, test, arg = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else None
tmp = tempfile.mkdtemp(prefix='fm2bisect-')
# BISECT_BASE=<file>: addresses enabled in every step besides the ones bisected, for an INTERACTION: keep one half on
# and bisect the other, then the reverse (30 Nov: the vinyl drawn grey needed one function from each half).
base = open(os.environ['BISECT_BASE']).read().split() if os.environ.get('BISECT_BASE') else []
def bad(addrs, tag):
    f = os.path.join(tmp, tag + '.txt')
    open(f, 'w').write('\n'.join(addrs + base) + '\n')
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
    if test == 'racefreeze':
        # the kept build's --racenow AI race: bad when it has drawn fewer than <frames> frames after <seconds> (1 Dec:
        # a kept build froze 13 s into the race, at frame ~2,800; a good one is past 3,500 at 40 s)
        secs, frames = (arg or '40:3500').split(':')
        out = subprocess.run([os.path.join(HERE, 'route.sh'), exe, secs, 'none', '--racenow=race=0,ai=1'], env=env, capture_output=True, text=True).stdout
        got = [int(x) for x in re.findall(r'"frame": (\d+)', out)]
        n = got[-1] if got else 0
        b = n < int(frames)
        print('%-16s n=%-5d frame %d at %s s -> %s' % (tag, len(addrs), n, secs, 'BAD' if b else 'ok'), flush=True)
        return b
    if test == 'raceshot':
        # the kept build's --racenow AI race, a screenshot <seconds> in: bad when the box's mean brightness is over <max>
        # (1 Dec: white glows under the cars instead of their shadows; under the player's car 480,640,800,710: 15-18
        # right, 80-182 wrong; 32:480,640,800,710:50)
        secs, box, most = arg.split(':')
        run = subprocess.Popen([os.path.join(HERE, 'route.sh'), exe, str(int(secs) + 15), 'none', '--racenow=race=0,ai=1'], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        import time
        time.sleep(int(secs) + 1)
        png = os.path.join(tmp, tag + '.png'); ctl = os.path.join(HERE, '../../fm2ctl.py')
        subprocess.run(['python3', '-I', ctl, 'shot', png], capture_output=True)
        subprocess.run(['python3', '-I', ctl, 'quit'], capture_output=True); run.wait()
        x0, y0, x1, y1 = map(int, box.split(','))
        code = ('from PIL import Image; im = Image.open(%r).convert("L").crop((%d, %d, %d, %d)); '
                'print(sum(im.getdata()) / im.width / im.height)' % (png, x0, y0, x1, y1))
        out = subprocess.run(['distrobox', 'enter', 'regpu', '--', 'python3', '-I', '-c', code], capture_output=True, text=True).stdout
        v = float(out.split()[-1]) if out.split() else 999.0
        b = v > float(most)
        print('%-16s n=%-5d brightness %.0f -> %s' % (tag, len(addrs), v, 'BAD' if b else 'ok'), flush=True)
        return b
    if test == 'racedraws':
        # the race's draw calls a frame (the renderer's last 'frame N: X draws' line by <t> s): bad when over <most>
        # (6 Dec: round 68's kept build drew 2,100-2,600 a frame late in the race where plain draws ~1,700, and ran 7%
        # slower, GPU-bound)
        t, most = arg.split(':')
        subprocess.run([os.path.join(HERE, 'route.sh'), exe, t, 'none', '--racenow=race=0,ai=1'], env=dict(env, ROUTE_STEP='5'), capture_output=True, text=True)
        log = os.path.join(os.environ.get('FM2_RUNNER', os.path.join(HERE, '..', '..', '..', '..', 'FM2-ReGPU')), 'out', 'run', 'fm2.log')
        d = [int(x) for x in re.findall(r'renderer: frame \d+: (\d+) draws', open(log, errors='replace').read())]
        n = max(d[-3:]) if d else 0
        b = n > int(most) or not d
        print('%-16s n=%-5d draws %d -> %s' % (tag, len(addrs), n, 'BAD' if b else 'ok'), flush=True)
        return b
    if test == 'raceslow':
        # the reverse of racefps: bad when it draws fewer than <frames> from <t0> to <t1> s (6 Dec: round 67's kept build
        # ~8% slower than plain)
        t0, t1, least = arg.split(':')
        out = subprocess.run([os.path.join(HERE, 'route.sh'), exe, t1, 'none', '--racenow=race=0,ai=1'], env=dict(env, ROUTE_STEP='5'), capture_output=True, text=True).stdout
        fr = {int(t): int(f) for t, f in re.findall(r'^(\d+) s: .*?"frame": (\d+)', out, re.M)}
        n = fr.get(int(t1), 0) - fr.get(int(t0), 0)
        b = n < int(least)
        print('%-16s n=%-5d frames %d from %s to %s s -> %s' % (tag, len(addrs), n, t0, t1, 'BAD' if b else 'ok'), flush=True)
        return b
    if test == 'racefps':
        # the kept build's --racenow AI race: bad when it draws more than <frames> frames from <t0> to <t1> s (1 Dec: a
        # kept build ~10% faster than plain, so something skipped work; plain ~3,480 from 30 to 60 s)
        t0, t1, most = arg.split(':')
        out = subprocess.run([os.path.join(HERE, 'route.sh'), exe, t1, 'none', '--racenow=race=0,ai=1'], env=dict(env, ROUTE_STEP='5'), capture_output=True, text=True).stdout
        fr = {int(t): int(f) for t, f in re.findall(r'^(\d+) s: .*?"frame": (\d+)', out, re.M)}
        n = fr.get(int(t1), 0) - fr.get(int(t0), 0)
        b = n > int(most) or n <= 0
        print('%-16s n=%-5d frames %d from %s to %s s -> %s' % (tag, len(addrs), n, t0, t1, 'BAD' if b else 'ok'), flush=True)
        return b
    if test == 'tourshot':
        tourfile, profile, box, least = arg.split(':')
        prof = os.path.expanduser('~/.local/share/fm2-regpu/prefix/pfx/drive_c/users/steamuser/Documents/fm2/profiles')
        subprocess.run(['rm', '-rf', prof + '/TU-run']); subprocess.run(['cp', '-a', prof + '/' + profile, prof + '/TU-run'])
        log = os.path.join(HERE, '../../../../FM2-ReGPU/out/run/fm2.log')
        if os.path.exists(log): os.remove(log)
        env.update(FM2_TOUR=open(tourfile).read().strip(), FM2_PROFILE='TU-run')
        run = subprocess.Popen([os.path.join(HERE, 'route.sh'), exe, '150', 'none'], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        import time
        for _ in range(140):
            time.sleep(1)
            if os.path.exists(log) and re.search(r'step \d+/\d+ WAIT:60', open(log, errors='replace').read()): break
        time.sleep(4)
        png = os.path.join(tmp, tag + '.png'); ctl = os.path.join(HERE, '../../fm2ctl.py')
        subprocess.run(['python3', '-I', ctl, 'shot', png], capture_output=True)
        subprocess.run(['python3', '-I', ctl, 'quit'], capture_output=True); run.wait()
        x0, y0, x1, y1 = map(int, box.split(','))
        code = ('from PIL import Image; im = Image.open(%r).convert("L").crop((%d, %d, %d, %d)); '
                'print(sum(im.getdata()) / im.width / im.height)' % (png, x0, y0, x1, y1))
        out = subprocess.run(['distrobox', 'enter', 'regpu', '--', 'python3', '-I', '-c', code], capture_output=True, text=True).stdout
        v = float(out.split()[-1]) if out.split() else 0.0
        b = v < float(least)
        print('%-16s n=%-5d brightness %.0f -> %s' % (tag, len(addrs), v, 'BAD' if b else 'ok'), flush=True)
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
