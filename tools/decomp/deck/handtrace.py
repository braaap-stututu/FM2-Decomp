"""Handling trace: the race cars' state over time, read from guest memory through the debug server (fm2ctl.py), to
compare a kept build with the plain one by what the cars do (the shift-engine idea: speed, position, yaw over a
manoeuvre), on top of the function-level checks.

  handtrace.py find                      in a running race: the CCar objects (vtable 0x8200311C at +0)
  handtrace.py dump <out.json> [n] [dt]  n snapshots (default 6), dt s apart (default 0.5), of each car's first 4 KB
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
