#!/usr/bin/env python3
"""How much of the physics code src/physics/ covers, in instructions, and the largest functions it leaves.

  readable_cov.py [first=82653D00] [end=82678000] [how many of the rest to list]

Covered: a function the model replaces, or one only those call (it is written out inside them), stopping at what the
model still calls in the game (CallGame). Ran: on any route in out/cov_*.tsv."""
import glob, os, re, sys
os.chdir(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
first, end, show = sys.argv[1] if len(sys.argv) > 1 else '82653D00', sys.argv[2] if len(sys.argv) > 2 else '82678000', int(sys.argv[3]) if len(sys.argv) > 3 else 40
calls, size, cur = {}, {}, None
for f in glob.glob('out/ppc_tu4_rexenon/ppc_recomp.*.cpp'):
    for l in open(f, errors='replace'):
        m = re.match(r'(?:PPC_FUNC_IMPL|DEFINE_REX_FUNC|PPC_FUNC)\((?:__imp__)?sub_([0-9A-F]{8})\)', l)
        if m:
            cur = m[1]; calls.setdefault(cur, set()); size[cur] = 0
            continue
        if cur and re.match(r'\s*// [a-z]', l): size[cur] += 1
        m = re.search(r'\bsub_([0-9A-F]{8})\(ctx', l)
        if m and cur: calls[cur].add(m[1])
src = ''.join(open(f).read() for f in glob.glob('src/physics/*.cpp') + glob.glob('src/physics/*.h'))
model = set(re.findall(r'PHYSICS_REPLACE\(([0-9A-F]{8})', src))
game = set(re.findall(r'sub_([0-9A-F]{8})', src)) - model
ran = {m[1] for f in glob.glob('out/cov_*.tsv') for l in open(f) if (m := re.match(r'(82[0-9A-F]{6})\b', l))}
covered, todo = set(), list(model)
while todo:
    a = todo.pop()
    if a in covered or a in game: continue
    covered.add(a); todo += calls.get(a, ())
all_ = {a for a in size if first <= a < end}
z = lambda s: sum(size[a] for a in s)
print('%d replaced; %s-%s: covered %d of %d instructions (%.1f%%); of what ran %d of %d (%.1f%%)' % (len(model), first, end,
      z(all_ & covered), z(all_), 100 * z(all_ & covered) / z(all_), z(all_ & ran & covered), z(all_ & ran), 100 * z(all_ & ran & covered) / z(all_ & ran)))
for a in sorted(all_ - covered, key=lambda a: -size[a])[:show]:
    print(a, size[a], 'ran' if a in ran else '-')
