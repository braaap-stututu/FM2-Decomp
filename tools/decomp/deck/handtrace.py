"""Handling trace: the race cars' state over time, read from guest memory through the debug server (fm2ctl.py), to
compare a kept build with the plain one by what the cars do (the shift-engine idea: speed, position, yaw over a
manoeuvre), on top of the function-level checks.

  handtrace.py find                      in a running race: the CCar objects (vtable 0x8200311C at +0)
  handtrace.py dump <out.json> [n] [dt]  n snapshots (default 6), dt s apart (default 0.5), of each car's first 4 KB
  handtrace.py track <out.json> [secs] [dt]   each car's race clock (+0xF38), position (+0x10, x y z) and velocity
                                         (+0x50, x y z) every dt s (default 0.25) for secs (default 30)
  handtrace.py compare <a.json> <b.json>  car by car (in the order found), position and speed apart at the same race
                                         clock (interpolated), and the field's mean/max speed. Races aren't
                                         deterministic (7 Dec: two plain runs of race=0 drifted up to 840 m apart
                                         within 45 s), so the gate is the field's mean speed over a common clock
                                         window: race clock 34-76 s, plain 59.49-59.57 m/s (4 runs), kept 74i
                                         59.39-59.50 (3 runs): overlapping, kept maybe 0.1% lower
  handtrace.py profile <plain.json>... -- <run.json>...   each run's cars' mean speeds (race clock 34-76 s), sorted:
                                         the plain runs give a band per rank; a run's ranks outside it are flagged
                                         (8 Dec: the sorted profile repeats to ~1 m/s across plain runs, a field mean
                                         hides whether one car crashed or all slowed)
  handtrace.py fields <dump.json>        float fields that move like a position (|change| ~ speed * dt) or hold
                                         steady like a speed, per car: to choose what to trace
The game must be running with FM2_DEBUG=1 (route.sh starts it so).
"""
import json, os, struct, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
CTL = os.path.join(HERE, '..', '..', 'fm2ctl.py')
CCAR_VT = os.environ.get('HT_VTABLE', '82122370')  # TRefCountedObject<CCarDynamics> (a CRigidBody); CCar (8200311C) holds no moving state


def ctl(*args):
    out = subprocess.run([sys.executable, '-I', CTL] + list(args), capture_output=True, text=True, timeout=60).stdout
    return json.loads(out) if out.strip().startswith('{') else {'raw': out}


def find():
    r = ctl('findhex', CCAR_VT)
    return [h['address'] for h in r.get('hits', [])]


def peek(a, n=4096):
    return bytes.fromhex(ctl('peek', a, str(n)).get('hex', ''))


def state(b):
    f = lambda o: struct.unpack_from('>f', b, o)[0]
    return [f(0xF38), f(0x10), f(0x14), f(0x18), f(0x50), f(0x54), f(0x58)]


def at(tr, t):
    for p, q in zip(tr, tr[1:]):
        if p[0] <= t <= q[0] and q[0] > p[0]:
            w = (t - p[0]) / (q[0] - p[0])
            return [a + w * (b - a) for a, b in zip(p, q)]
    return None


def main(argv):
    if argv[1] == 'find':
        print(' '.join(find()))
    elif argv[1] == 'dump':
        n = int(argv[3]) if len(argv) > 3 else 6
        dt = float(argv[4]) if len(argv) > 4 else 0.5
        cars = find()
        snaps = []
        for i in range(n):
            t = time.time()
            snaps.append({'t': t, 'cars': {c: peek(c).hex() for c in cars}})
            time.sleep(max(0, dt - (time.time() - t)))
        json.dump({'cars': cars, 'snaps': snaps}, open(argv[2], 'w'))
        print('%d cars, %d snapshots -> %s' % (len(cars), n, argv[2]))
    elif argv[1] == 'track':
        secs = float(argv[3]) if len(argv) > 3 else 30
        dt = float(argv[4]) if len(argv) > 4 else 0.25
        cars = find()
        tr = {c: [] for c in cars}
        end = time.time() + secs
        while time.time() < end:
            t = time.time()
            for c in cars:
                b = peek(c, 0xF40)
                if len(b) == 0xF40:
                    tr[c].append(state(b))
            time.sleep(max(0, dt - (time.time() - t)))
        json.dump({'cars': cars, 'tracks': tr}, open(argv[2], 'w'))
        print('%d cars, %d samples -> %s' % (len(cars), min(len(v) for v in tr.values()) if tr else 0, argv[2]))
    elif argv[1] == 'compare':
        A, B = json.load(open(argv[2])), json.load(open(argv[3]))
        worst = 0
        # the cars' heap order differs run to run: pair each with the other run's car nearest it at a's first sample
        pairs, free = [], list(B['cars'])
        for ca in A['cars']:
            s0 = A['tracks'][ca][0]
            d = lambda cb: ((lambda o: 1e18 if o is None else (s0[1] - o[1]) ** 2 + (s0[3] - o[3]) ** 2)(at(B['tracks'][cb], s0[0])))
            cb = min(free, key=d); free.remove(cb); pairs.append((ca, cb))
        for i, (ca, cb) in enumerate(pairs):
            ta, tb = A['tracks'][ca], B['tracks'][cb]
            ds, dv = [], []
            for s in ta:
                o = at(tb, s[0])
                if o:
                    ds.append(((s[1] - o[1]) ** 2 + (s[3] - o[3]) ** 2) ** 0.5)
                    dv.append(abs(sum(x * x for x in s[4:7]) ** 0.5 - sum(x * x for x in o[4:7]) ** 0.5))
            if ds:
                worst = max(worst, max(ds))
                print('car %d: %d common samples, position apart max %.2f m (mean %.2f), speed apart max %.2f m/s'
                      % (i, len(ds), max(ds), sum(ds) / len(ds), max(dv)))
            else:
                print('car %d: no common race clock' % i)
        print('worst position apart: %.2f m' % worst)
        # over the race-clock window both runs cover (the mean speed depends on the window)
        lo = max(min(s[0] for c in D['cars'] for s in D['tracks'][c]) for D in (A, B)) + 1
        hi = min(max(s[0] for c in D['cars'] for s in D['tracks'][c]) for D in (A, B)) - 1
        print('race clock %.1f-%.1f s:' % (lo, hi))
        for n, D in (('a', A), ('b', B)):
            sp = [sum(x * x for x in s[4:7]) ** 0.5 for c in D['cars'] for s in D['tracks'][c] if lo <= s[0] <= hi]
            print('%s: field mean speed %.2f m/s, max %.2f, max |vy| %.2f' % (n, sum(sp) / len(sp), max(sp),
                  max(abs(s[5]) for c in D['cars'] for s in D['tracks'][c])))
    elif argv[1] == 'profile':
        k = argv.index('--')
        prof = lambda f: sorted(sum(sum(x * x for x in s[4:7]) ** 0.5 for s in v if 34 <= s[0] <= 76) /
                                max(1, sum(1 for s in v if 34 <= s[0] <= 76)) for v in json.load(open(f))['tracks'].values())
        plain = [prof(f) for f in argv[2:k]]
        lo = [min(p[i] for p in plain) - 0.5 for i in range(len(plain[0]))]
        hi = [max(p[i] for p in plain) + 0.5 for i in range(len(plain[0]))]
        print('band  ' + ' '.join('%.1f-%.1f' % (a, b) for a, b in zip(lo, hi)))
        for f in argv[k + 1:]:
            p = prof(f)
            out = [i for i, x in enumerate(p) if not lo[i] <= x <= hi[i]] if len(p) == len(lo) else ['cars']
            print('%s %s%s' % (os.path.basename(f), ' '.join('%.1f' % x for x in p),
                               '' if not out else '  -> %d of %d ranks outside' % (len(out), len(p))))
    elif argv[1] == 'fields':
        d = json.load(open(argv[2]))
        for c in d['cars']:
            rows = [bytes.fromhex(s['cars'][c]) for s in d['snaps'] if s['cars'].get(c)]
            ts = [s['t'] for s in d['snaps']]
            if len(rows) < 2:
                continue
            out = []
            for o in range(0, min(len(r) for r in rows) - 3, 4):
                v = [struct.unpack_from('>f', r, o)[0] for r in rows]
                if any(x != x or abs(x) > 1e6 for x in v):
                    continue
                steps = [(v[i + 1] - v[i]) / (ts[i + 1] - ts[i]) for i in range(len(v) - 1)]
                moving = all(abs(s) > 0.5 for s in steps) and max(steps) - min(steps) < 0.5 * max(abs(s) for s in steps) + 5
                if moving:
                    out.append('+0x%03X %s (rate %.1f/s)' % (o, ' '.join('%.2f' % x for x in v), sum(steps) / len(steps)))
            print('car %s: %d moving floats' % (c, len(out)))
            for l in out[:40]:
                print('  ' + l)


if __name__ == '__main__':
    main(sys.argv)
