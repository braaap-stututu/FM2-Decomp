"""Which physics-tree functions read the car's loaded physics parameters, by name (from physfields.py).
The car data builder 825B5558 calls each table's loader with r3 = its struct + a fixed offset (disassembly, 6 Dec):
weight 825AE888 +1184, body aero 825AEAB8 +1216, front/rear wing aero 825AF5D8 (fields by 825AF108) +1392/+1472,
brakes 825AF748 +1552, differential 825B0E70 +2056; springs/anti-sway/tyres go to other structs (r29, not mapped).
A read is a load at one of those offsets from any register, so one matching field is weak evidence; several are not.
  physreaders.py [kept list] -> functions with the fields they read, most fields first
"""
import collections, glob, json, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ppcdir
BASES = {'825AE888': [('', 1184)], '825AEAB8': [('', 1216)], '825AF748': [('', 1552)], '825B0E70': [('', 2056)],
         '825AF108': [('Front:', 1392), ('Rear:', 1472)]}
F = collections.defaultdict(set)
for l in open(os.path.join(ROOT, 'out', 'decomp', 'physfields.tsv')):
    a, v, o, t, n = l.rstrip('\n').split('\t')
    for p, b in BASES.get(a, []) if v == 'v_param_r3' else []:
        F[b + int(o, 16)].add(p + n)
s = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'symbols.json')))
x = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'xrefs.json')))
CL = r'(CPhysicsWorld|CTireModel|CCar|CBaseCarModel|CCarModel|CBrakePartModel|CPhysics|CForzaPhysics|CSpringDamper|RacingAI::CAICar)::'
callers = collections.Counter(c for v in x.values() for c in set(v['calls']))
roots = [a for a, v in s.items() if re.match(CL, v['name'])]; seen = set(roots); todo = list(roots)
while todo:
    for c in x.get(todo.pop(), {}).get('calls', []):
        if c in seen or c not in s or s[c]['kind'] in ('library', 'init') or callers[c] > 25: continue
        seen.add(c); todo.append(c)
kept = set(open(sys.argv[1]).read().split()) if len(sys.argv) > 1 else set()
hits = collections.defaultdict(set)
for f in glob.glob(os.path.join(ppcdir.ppc_tu4(), 'ppc_recomp.*.cpp')):
    cur = None
    for line in open(f):
        m = re.match(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\)', line)
        if m: cur = m.group(1); continue
        if cur in seen:
            m = re.match(r'\s*// (?:lfs|lwz|lbz|lfd|lhz) \w+,(\d+)\(r\d+\)', line)
            if m and int(m.group(1)) in F: hits[cur].add(int(m.group(1)))
print('%d mapped offsets; %d physics functions read them' % (len(F), len(hits)))
for a, h in sorted(hits.items(), key=lambda kv: (-len(kv[1]), kv[0])):
    print(a, 'kept' if a in kept else '    ', '%-20s' % s[a]['name'][:20], '; '.join('/'.join(sorted(F[o])) for o in sorted(h)))
