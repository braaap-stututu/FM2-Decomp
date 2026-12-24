"""Finds the tuning sliders a car corners hardest with, on the test track (src/physics/proving.cpp), aero left alone.

  python3 -I tools/decomp/deck/tune_search.py <build dir> <class 0-10> <car id> [generations] [max]
      a differential evolution over 16 sliders: 36 set-ups a generation, some 15 manoeuvres each. It takes off for sliding,
      spinning out of corners, slower acceleration; with "max" it counts nothing but grip (those cars spin).
  python3 -I tools/decomp/deck/tune_search.py laps <log>...
      lap times out of FM2_LAPLOG files: the first car's, from 45 s on

To race a set-up: FM2_TUNE="<kg> <front weight> t<n>=<v> ...", as this prints it. The AI plans its corners from tyres, weight and
wings alone, so it drives a car that grips more no faster: FM2_TUNE_PACE="<front weight> 1.2" makes it. FM2_ALONE=1 takes the
other cars out of the way: without it traffic is worth more than any set-up."""
import math, os, random, re, subprocess, sys, tempfile, time
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
# slider: its number, its ends (psi, degrees, the game's own units for springs, bars and dampers, Nm)
SLIDERS = dict(pf=(20, 15, 55), pr=(31, 15, 55), camf=(21, -5, 5), camr=(32, -5, 5), toef=(22, -5, 5), toer=(33, -5, 5), sprf=(24, 20, 120), sprr=(35, 20, 120),
    barf=(25, 1, 40), barr=(36, 1, 40), bumpf=(27, 1, 20), bumpr=(38, 1, 20), rebf=(28, 1, 20), rebr=(39, 1, 20), lockon=(40, 0, 2000), lockoff=(41, 0, 1000))
SEARCHED = {**{k: (lo, hi) for k, (_, lo, hi) in SLIDERS.items()}, 'pf': (22, 36), 'pr': (20, 40), 'toef': (-2, 1), 'toer': (-1.5, 2)}
OFF = 'u26B0=0 u26B4=0 u26B8=0 u26C0=2 warm=190'  # no assists, tyres simulated and warm
CORNERS = ('c50', 'c90', 'c130'); TURNS = ('t50', 't90', 't130')
KINDS = {**{f'c{v}': f'grip speed={v}' for v in (50, 90, 130)}, **{f't{v}': f'turn speed={v} time=3 pedal=1' for v in (50, 90, 130)},
    'trail': 'brake speed=110 to=40 stick=.35 pedal=.25', 'lift': 'brake speed=100 to=60 stick=.7 pedal=0', 'go': 'launch time=22 u26B4=1',
    'exit': 'exit speed=60 time=3 stick=.6', **{f'x{a}{b}': f'exit speed={a} time=3 stick={b} u26B4=1' for a in (45, 60, 90) for b in (.6, .9)}}

def words(t): return ' '.join('t%d=%.5f' % (SLIDERS[k][0], (v - SLIDERS[k][1]) / (SLIDERS[k][2] - SLIDERS[k][1])) for k, v in t.items())

class Track:  # the game, waiting for tests
    def __init__(self, build, kind, car):
        self.at = tempfile.mkdtemp(prefix='tune'); self.n = 0
        open(self.at + '/q', 'w').write('car show only=0\n')
        wine = lambda p: 'Z:' + p.replace('/', '\\')
        env = dict(os.environ, FM2_PROVING_FOLLOW='1', FM2_PROVING=wine(self.at + '/q'), FM2_PROVING_OUT=wine(self.at + '/a'))
        self.game = subprocess.Popen(['tools/decomp/deck/route.sh', build + '/fm2.exe', '36000', 'none', f'--racenow=race=7,ai=1,class={kind},car={car}'],
            cwd=ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    def ask(self, lines):
        self.n += 1; q, a = f'{self.at}/q.{self.n}', f'{self.at}/a.{self.n}'
        open(q + '.part', 'w').write('\n'.join(lines) + '\n'); os.rename(q + '.part', q)
        while not os.path.exists(a):
            if self.game.poll() is not None: sys.exit('the game ended')
            time.sleep(.05)
        out = {}
        for l in open(a):
            p = l.rstrip('\n').split('\t')
            if len(p) == 4: out[p[1]] = {k: float(v) for k, v in re.findall(r'(\S+?)=(-?[\d.e+-]+)(?= |$)', p[3])}
        return out
    def drive(self, tunes):
        r = self.ask([f'{i}|{k} {b.replace(" ", " " + OFF + " ", 1)} only=0 {words(t)}' for i, t in enumerate(tunes) for k, b in KINDS.items()])
        return [{k: r[f'{i}|{k}'] for k in KINDS} for i in range(len(tunes))]
    def end(self):
        open(f'{self.at}/q.{self.n + 1}', 'w').write('end\n'); subprocess.run([sys.executable, '-I', 'tools/fm2ctl.py', 'quit'], cwd=ROOT)

def grip(b, stock): return sum(b[c]['gees'] / stock[c]['gees'] - 1 for c in CORNERS) / 3 * 100
def score(b, stock, only_grip):
    g = grip(b, stock)
    if only_grip: return g
    g -= sum(max(0, b[c]['slid'] - 4) for c in CORNERS) * .7 + sum(max(0, b[c]['slid'] - 5) for c in TURNS) * .7
    g -= max(0, b['exit']['slid'] - 6) * .1 + max(0, stock['exit']['gained'] - b['exit']['gained']) * .05
    g -= (b['go']['km'] / stock['go']['km'] - 1) * 150 if b['go']['km'] else 20
    for c in KINDS:
        if c[0] == 'x': g -= max(0, b[c]['slid'] - max(6, stock[c]['slid'] * 1.3)) * .25 + max(0, stock[c]['gained'] * .95 - b[c]['gained']) * .2
    for c in ('trail', 'lift'): g -= max(0, b[c]['turned'] - max(stock[c]['turned'], 1) * 1.35) * .2
    return g

def search(build, kind, car, generations, only_grip):
    track = Track(build, kind, car); names = list(SEARCHED); size = 36
    inside = lambda k, v: min(max(v, SEARCHED[k][0]), SEARCHED[k][1])
    stock = track.drive([{}])[0]
    start = {k: (lo + hi) / 2 for k, (lo, hi) in SEARCHED.items()} | dict(pf=30, pr=30, camf=-.5, camr=-.5, toef=0, toer=0)
    all_ = [{k: inside(k, start[k] + random.uniform(-f, f) * (SEARCHED[k][1] - SEARCHED[k][0])) for k in names} for f in [random.choice((.1, .25, .5, 1)) for _ in range(size)]]
    points = [score(b, stock, only_grip) for b in track.drive(all_)]
    for g in range(generations):
        order = sorted(range(size), key=lambda i: -points[i]); tried = []
        for i in range(size):
            far, cross, always = random.uniform(.4, .9), random.choice((.3, .9)), random.choice(names)
            best, a, b = all_[random.choice(order[:6])], random.choice(all_), random.choice(all_)
            tried.append({k: inside(k, all_[i][k] + far * (best[k] - all_[i][k] + a[k] - b[k])) if random.random() < cross or k == always else all_[i][k] for k in names})
        for i, p in enumerate(score(b, stock, only_grip) for b in track.drive(tried)):
            if p >= points[i]: all_[i], points[i] = tried[i], p
        i = max(range(size), key=lambda i: points[i])
        if g % 10 == 9 or g == generations - 1: print(g + 1, round(points[i], 2), {k: round(v, 2) for k, v in all_[i].items()}, flush=True)
    print('grip %+.1f%%' % grip(track.drive([all_[i]])[0], stock)); print(words(all_[i])); track.end()

def laps(file):
    d = [[float(x) for x in l.split('\t')] for l in open(file) if l.count('\t') == 15 and l.endswith('\n') and l.split('\t', 2)[1] == '0']
    t = [0]  # by the distance and the speed: the log's own clock counts steps
    for a, b in zip(d, d[1:]):
        m, v = math.dist(a[2:5], b[2:5]), (a[5] + b[5]) / 2; t.append(t[-1] + (m / v if v > 3 and m < 30 else .05))
    i = next((i for i in range(len(d)) if t[i] > 45), len(d)); out = []
    if i == len(d): return out
    line, last = d[i], t[i]
    while i < len(d):
        if t[i] - last > 40 and math.dist(d[i][2:5], line[2:5]) < 25:
            i = min(range(i, min(i + 40, len(d))), key=lambda k: math.dist(d[k][2:5], line[2:5])); out.append(t[i] - last); last = t[i]; i += 20
        i += 1
    return out

if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == 'laps':
        for f in sys.argv[2:]: print(os.path.basename(f), ' '.join('%.2f' % x for x in laps(f)))
    elif len(sys.argv) > 3: search(sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]) if len(sys.argv) > 4 else 60, 'max' in sys.argv[5:])
    else: print(__doc__)
