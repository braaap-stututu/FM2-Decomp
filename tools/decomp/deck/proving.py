#!/usr/bin/env python3
"""The proving ground (src/physics/proving.cpp): what each slider and part does to braking, launching and cornering.

  proving.py tests > <tests>            the whole set of tests, a line each
  proving.py race > <tests>             the top springs, dampers, bars and wings with their sliders, and tyre compounds
  proving.py report <results.tsv>...    per change, the middle of all cars' differences from the untuned car, and how many
                                        cars gained and lost
"""
import collections, re, statistics, sys

NO, ON = 'u26B0=0 u26B4=0 u26B8=0', 'u26B0=1 u26B4=0 u26B8=0'
AXLE = 'pressure camber toe caster springs bar height bump rebound lockon lockoff'.split()
def both(i, v): return f't{20 + i}={v} t{31 + i}={v}'

def changes():
    """name -> settings, all against the untuned car"""
    out = {}
    for v in (0, .25, .75, 1):
        for i, n in enumerate(AXLE):
            if n in ('pressure', 'camber', 'toe', 'caster'): continue
            out[f'{n}={v}'] = both(i, v)
            if n in ('springs', 'bar', 'height'):
                out[f'front{n}={v}'] = f't{20 + i}={v}'; out[f'rear{n}={v}'] = f't{31 + i}={v}'
        out[f'frontwing={v}'] = f't0={v}'; out[f'rearwing={v}'] = f't1={v}'; out[f'wings={v}'] = f't0={v} t1={v}'
    for deg in (-4, -3, -2, -1, 0, 1):
        for w, i in (('front', 21), ('rear', 32)): out[f'{w}camber={deg}'] = f't{i}={(deg + 5) / 10:.3f}'
        out[f'camber={deg}'] = both(1, f'{(deg + 5) / 10:.3f}')
    for deg in (-1, -.5, .5, 1):
        for w, i in (('front', 22), ('rear', 33)): out[f'{w}toe={deg}'] = f't{i}={(deg + 5) / 10:.3f}'
    for deg in (1, 3, 7): out[f'caster={deg}'] = both(3, f'{(deg - 1) / 6:.3f}')
    for split in (.1, .3, .5, .7): out[f'split={split}'] = f't14={split}'
    # parts
    out |= {'weight-10%': 'd4A0*=.9', 'weight-22%': 'd4A0*=.78', 'intake+10%': 'd890+=.103', 'engine+51%': 'd890+=.51',
            'flywheel-50%': 'd7D4*=.5', 'clutch-60%': 'd7C8*=.4 d7CC*=.4', 'gearbox-50%': 'd7D8*=.5', 'driveline-30%': 'd804*=.7',
            'brakes+5%': 'd610*=1.05', 'drag-3%': 'd26C4*=.97'}
    for mm in (10, 20, 40):
        # (the tyre stays as high: its sidewall is a share of its width)
        out[f'width+{mm}'] = f'd26CC+={mm / 10 * 1.08} wide+={mm}'
        out[f'rearwidth+{mm}'] = f'd26CC+={mm / 20 * 1.08} rearwide+={mm}'
    for inch in (1, 2, 3): out[f'rim+{inch}'] = f'd26CC+={inch * 2.72} rim+={inch}'
    return out

def tests():
    print('car show')
    fine = [k / 100 for k in (*range(5, 28, 5), *range(28, 45), *range(45, 101, 5))]
    for k in fine:
        for name, a in (('no', NO), ('abs', ON)): print(f'pressure={k:.2f}|brake-{name} brake speed=100 to=5 runs=2 {a} t11={k}')
    for k in range(1, 11): # the same by the pedal, at the pressure the car has
        print(f'pedal={k / 10}|brake-no brake speed=100 to=5 {NO} pedal={k / 10}')
        print(f'pressure={k / 10}|steer-no brake speed=80 to=20 stick=.5 {NO} t11={k / 10}')
        print(f'pressure={k / 10}|steer-abs brake speed=80 to=20 stick=.5 {ON} t11={k / 10}')
    for p in (30, 32, 34, 36, 38, 40, 44, 50):
        for b in (.3, .4, .44, .47, .5, .53, .56, .6, .7): print(f'bias={b}@{p}|brake-no brake speed=100 to=5 {NO} t11={p / 100} t12={b}')
    for b in (.3, .4, .45, .55, .6, .7): print(f'bias={b}|brake-abs brake speed=100 to=5 runs=2 {ON} t12={b}')
    for t in range(15, 56, 2):
        share = both(0, f"{(t - 15) / 40:.4f}")
        print(f'psi={t}|corner60 corner speed=60 time=12 {NO} u26C0=2 warm=180 {share}')
        print(f'psi={t}|corner100 corner speed=100 time=12 {NO} u26C0=2 warm=180 {share}')
        print(f'psi={t}|brake-abs brake speed=100 to=5 runs=2 {ON} u26C0=2 warm=180 {share}')
    for f in range(60, 341, 20): print(f'warm={f}|corner60 corner speed=60 time=12 {NO} u26C0=2 warm={f}')
    for v in range(12, 33): print(f'final*={v / 20:.2f}|launch launch time=45 {NO} u26B4=1 F{v / 20:.2f}')
    print(f'traction|launch launch time=40 {NO} u26B4=0')
    for name, s in [('untuned', '')] + list(changes().items()):
        s = re.sub(r'rearwide\+=(\d+)', r'WR\1', s); s = re.sub(r'wide\+=(\d+)', r'WF\1 WR\1', s); s = re.sub(r'rim\+=(\d+)', r'RF\1 RR\1', s)
        print(f'{name}|brake-abs brake speed=100 to=5 runs=3 {ON} {s}')
        print(f'{name}|launch launch time=45 {NO} u26B4=1 {s}')
        for v in (50, 90, 130): print(f'{name}|corner{v} corner speed={v} time=12 {NO} {s}')
        for v in (50, 90): print(f'{name}|turn{v} turn speed={v} time=2.5 pedal=.5 {NO} {s}')
        print(f'{name}|exit exit speed=45 time=3 stick=.6 {NO} {s}')

def race_parts():
    """The typical car with the top springs, dampers, bars and wings (medians of gamedb.slt), which have sliders"""
    s = []
    for side in (0x664, 0x6E8): # Def, Min and Max of springs, dampers, ride height and bars
        for at, how in ((0x14, '*=1.5'), (0x18, '=20'), (0x1C, '=120'), (0x20, '*=1.5'), (0x24, '=1'), (0x28, '=20'), (0x30, '*=1.5'), (0x34, '=1'), (0x38, '=20'),
                        (0x4, '+=-.048'), (0x8, '+=-.0576'), (0x48, '*=1.5'), (0x4C, '=1'), (0x50, '=40')): s.append(f'd{side + at:X}{how}')
    for side, v in ((0x570, (20, 20.4117, 40, 56.699)), (0x5C0, (25, 22.6796, 50, 68.0389))):
        s += [f'u{side:X}=1', f'd{side + 4:X}=.5'] + [f'd{side + 8 + i * 4:X}={x}' for i, x in enumerate(v)]
    return ' '.join(s) + ' ' + ' '.join(f't{base + i}=-1' for base in (20, 31) for i in (4, 5, 6, 7, 8))
def race_tests():
    print('car show')
    kinds = lambda name, s: [print(f'{name}|{k} {t}') for k, t in (('brake-abs', f'brake speed=100 to=5 runs=3 {ON} {s}'), ('launch', f'launch time=45 {NO} u26B4=1 {s}'),
        *((f'corner{v}', f'corner speed={v} time=12 {NO} {s}') for v in (50, 90, 130)), *((f'turn{v}', f'turn speed={v} time=2.5 pedal=.5 {NO} {s}') for v in (50, 90)),
        ('exit', f'exit speed=45 time=3 stick=.6 {NO} {s}'))]
    kinds('untuned', '')
    for c, g in (('street', 1.075), ('sport', 1.11), ('race', 1.18)): kinds(f'tyres-{c}', f'dE00*={g} d1A04*={g}') # (peak grip only)
    race = race_parts()
    kinds('raceparts', race)
    kinds('racewings', ' '.join(w for w in race.split() if w[1:4] in ('570', '574', '578', '57C', '580', '584', '5C0', '5C4', '5C8', '5CC', '5D0', '5D4')))
    for i, n in ((4, 'springs'), (5, 'bar'), (6, 'height'), (7, 'bump'), (8, 'rebound')):
        for v in (0, .15, .3, .5, .7, 1):
            kinds(f'raceparts:{n}={v}', f'{race} {both(i, v)}')
            if i < 7: kinds(f'raceparts:front{n}={v}', f'{race} t{20 + i}={v}'); kinds(f'raceparts:rear{n}={v}', f'{race} t{31 + i}={v}')
    for v in (0, .25, .75, 1):
        kinds(f'raceparts:wings={v}', f'{race} t0={v} t1={v}'); kinds(f'raceparts:frontwing={v}', f'{race} t0={v}'); kinds(f'raceparts:rearwing={v}', f'{race} t1={v}')

def read(files):
    got = {}
    for f in files:
        for l in open(f):
            car, name, kind, found = l.rstrip('\n').split('\t')
            got.setdefault((f, car), {}).setdefault(name, []).append(dict(re.findall(r'(\S+?)=(\S+)', found)))
    for c in got.values(): # the same test more than once: its mean
        for name, runs in c.items(): c[name] = runs[0] if len(runs) == 1 else {k: str(statistics.mean(float(r[k]) for r in runs)) for k in runs[0]}
    return got
MARKS = [('brake-abs', 'metres', '%'), ('launch', 'to60', '%'), ('launch', 'to100', '%'), ('launch', 'quarter', '%'), ('launch', 'top', '%')] + \
        [(f'corner{v}', 'gees', '%') for v in (50, 90, 130)] + [('turn50', 'answers', '%'), ('turn90', 'answers', '%'), ('turn90', 'overshoot', '%'), ('exit', 'gained', '%'), ('exit', 'turned', '%')]
def report(files):
    got = read(files)
    names = list(dict.fromkeys(n.split('|')[0] for c in got.values() for n in c if '|' in n))
    print(len(got), 'cars\n%-18s' % 'change', *('%16s' % (k + ':' + f) for k, f, _ in MARKS))
    for name in names:
        row = []
        for kind, field, _ in MARKS:
            d = []
            for c in got.values():
                a, b = c.get(f'{name.split(":")[0] if ":" in name else "untuned"}|{kind}'), c.get(f'{name}|{kind}')
                if a and b and float(a[field]) and float(b[field]): d.append(100 * (float(b[field]) / float(a[field]) - 1))
            row.append('%+6.2f %3d+%3d-' % (statistics.median(d), sum(x > .05 for x in d), sum(x < -.05 for x in d)) if d else '-')
        print('%-18s' % name, *('%16s' % r for r in row))

if __name__ == '__main__':
    tests() if sys.argv[1:] == ['tests'] else race_tests() if sys.argv[1:] == ['race'] else report(sys.argv[2:]) if sys.argv[1:2] == ['report'] else sys.exit(__doc__)
