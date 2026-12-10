"""The physics substep's code in one place (10 Dec): for each function the call trace found in the car substep
(stepfns.txt), its lifted C++ (from a lift set) with a header: address, the role docs/physics-model.md gives it, and
whether it is verified (kept) or why not. Written under out/ (game code: never committed).

  python3 -I tools/decomp/physextract.py <stepfns.txt> <kept list> <lift set dir> <reasons.tsv> [out dir]

Default out dir: out/physics-extract. Files are named NNN_ADDR.cpp in address order (stepfns.txt is sorted;
the call order is in docs/physics-model.md); index.md lists them with their status.
"""
import csv, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROLES = {  # from docs/physics-model.md
    '82673CB0': 'the car step (reads the rear downforce; calls the substep)',
    '8266B7C0': 'one substep', '8266B6D8': 'substep body', '82668280': 'per-substep car update (dt in f1)',
    '82663170': 'state machine (stall / launch?)', '8266A090': 'setup', '82668230': 'setup',
    '82668870': 'wheel ground contact (per wheel)', '82665208': 'wheel ground contact (per wheel)',
    '8266B560': 'forces and integration', '8266A7D0': 'wheel forces', '82665D18': 'suspension force (per wheel)',
    '826660C8': 'tyre force (per wheel: load, slip velocities, combined slip)', '8265EDB8': 'aerodynamics',
    '8266AA18': 'integration / write-back', '826617E0': 'integration (per wheel)', '8265F948': 'engine torque',
    '8265DC68': 'wheel geometry (per wheel)', '82572F48': 'matrix x vector', '825731C0': 'rotation from an axis',
}


def main(argv):
    step = open(argv[1]).read().split()
    kept = set(open(argv[2]).read().split())
    setdir = argv[3]
    reasons = dict(l.rstrip('\n').split('\t', 1) for l in open(argv[4]) if '\t' in l)
    out = argv[5] if len(argv) > 5 else os.path.join(ROOT, 'out', 'physics-extract')
    os.makedirs(out, exist_ok=True)
    ledger = {r['address']: r for r in csv.DictReader(open(os.path.join(ROOT, 'out', 'ledger.tsv')), delimiter='\t')}
    names = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'symbols.json')))
    bodies = {}
    for f in sorted(os.listdir(setdir)):
        if f.startswith('lift_') and f.endswith('.cpp'):
            t = open(os.path.join(setdir, f), encoding='utf-8', errors='replace').read()
            for m in re.finditer(r'static \w+ lifted_([0-9A-F]{8})\(.*?\n\}', t, re.S):
                bodies[m.group(1)] = m.group(0)
    index = ['# The physics substep\'s code (%d functions; %d verified)\n' % (len(step), len(set(step) & kept)), '',
             '| # | Address | Name | Role | Status |', '|---|---|---|---|---|']
    for i, a in enumerate(step):
        L = ledger.get(a, {})
        if a in kept:
            st = 'verified (kept): %s calls, 0 wrong' % L.get('calls', '?')
        elif a in bodies:
            st = 'lifted, not kept: %s/%s wrong (%s)' % (L.get('wrong', '?'), L.get('calls', '?'), L.get('what', '') or 'branches') if L else 'lifted, unchecked'
        else:
            st = 'not lifted: ' + reasons.get(a, '?')[:80]
        nm = names.get(a, {}).get('name', 'sub_' + a)
        role = ROLES.get(a, '')
        index.append('| %d | %s | %s | %s | %s |' % (i, a, nm, role, st))
        if a in bodies:
            with open(os.path.join(out, '%03d_%s.cpp' % (i, a)), 'w') as f:
                f.write('// %s  %s\n// role: %s\n// status: %s\n\n%s\n' % (a, nm, role or '(see docs/physics-model.md)', st, bodies[a]))
    open(os.path.join(out, 'index.md'), 'w').write('\n'.join(index) + '\n')
    print('%d functions, %d with code -> %s' % (len(step), sum(1 for a in step if a in bodies), out))


if __name__ == '__main__':
    main(sys.argv)
