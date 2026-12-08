"""Physics/handling coverage: the call tree from the virtuals of the car, tyre, brake, physics-world and AI-car classes
(the only named functions), stopping at shared utilities (over 25 callers) and library code. Rough: some physics sits
behind those shared functions. Physics is the first priority of this decomp (the user, 1 Dec 2026).
   python3 -I tools/decomp/physics_cov.py <kept list> [addresses that ran, default out/lift-info9/addresses.txt]
"""
import collections, json, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CLASSES = r'(CCarDynamics|CCarPartCollObj|CPhysicsWorld|CTireModel|CCar|CBaseCarModel|CCarModel|CBrakePartModel|CPhysics|CForzaPhysics|CSpringDamper|RacingAI::CAICar)::'
s = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'symbols.json')))
x = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'xrefs.json')))
kept = set(open(sys.argv[1]).read().split())
ran = set(open(sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'out', 'lift-info9', 'addresses.txt')).read().split())
roots = [a for a, v in s.items() if re.match(CLASSES, v['name'])]
callers = collections.Counter(c for v in x.values() for c in set(v['calls']))
seen, todo = set(roots), list(roots)
while todo:
    for c in x.get(todo.pop(), {}).get('calls', []):
        if c in seen or c not in s or s[c]['kind'] in ('library', 'init') or callers[c] > 25:
            continue
        seen.add(c); todo.append(c)
if os.environ.get('PHYS_TREE'):  # PHYS_TREE=<file>: write the tree's addresses (the physics-only keep, 8 Dec)
    open(os.environ['PHYS_TREE'], 'w').write('\n'.join(sorted(seen)) + '\n')
n, r, k = len(seen), len(seen & ran), len(seen & kept)
print('physics call tree: %d functions, %d ran (%.0f%%), %d kept (%.0f%%; %.0f%% of those that ran)' % (n, r, 100 * r / n, k, 100 * k / n, 100 * k / max(r, 1)))
