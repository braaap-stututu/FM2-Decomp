#!/usr/bin/env python3
"""Whether the words a check found different are ones nothing uses: the fourth lanes of vectors.

  lanes.py <function> <fm2.log>...

lift.cpp's log lines "words that differ" name addresses. A car's are told by its place (the lowest address less than 0x4000 below
that makes all of them known lanes); each is looked up among car.h's vectors and scalars. Prints what isn't a lane."""
import re, sys
src = open('src/physics/car.h').read()
def fields(name):
    body = re.search(r'struct %s : Object\n\{(.*?)\n\};' % name, src, re.S)[1]
    sc = {int(m[3], 16): m[2] for m in re.finditer(r'FIELD\((\w+), (\w+), (0x[0-9A-F]+)\)', body)}
    ve = {int(m[2], 16): m[1] for m in re.finditer(r'(?:VECTOR|PART)\((?:\w+, )?(\w+), (0x[0-9A-F]+)\)', body)}
    return sc, ve
car, wheel = fields('Car'), fields('Wheel')
matrices = {0x20 + i: 'orientation' for i in (0, 16, 32)} | {0x80 + i: 'world inertia' for i in (0, 16, 32)} | {0xB0 + i: 'its inverse' for i in (0, 16, 32)}
def what(d):
    if 0x11D0 <= d < 0x20D0:
        w, o = divmod(d - 0x11D0, 0x3C0)
        if o in wheel[0]: return 'SCALAR w%d.%s' % (w, wheel[0][o])
        if o - 12 in wheel[1] or 0xC0 <= o - 12 < 0x120: return 'lane'
        return '? w%d+%X' % (w, o)
    if d in car[0]: return 'SCALAR car.' + car[0][d]
    if d - 12 in car[1] or d - 12 in matrices: return 'lane'
    return '? car+%X' % d
seen = {}
for f in sys.argv[2:]:
    for l in open(f, errors='replace'):
        m = re.search(r'lift: %s words that differ \([^)]*\):(.*)' % sys.argv[1], l)
        if not m: continue
        words = [int(x, 16) for x in m[1].split()]
        while words:
            # the car whose place explains most of what is left
            best = max(((sum(what(w - c) == 'lane' for w in words if 0 <= w - c < 0x4000), c) for c in {w - o for w in words[:4] for o in (0x5C, 0x6C, 0x7C, 0x9C, 0xBC, 0x2C, 0x126C)}))
            if best[0] == 0:
                for w in words: seen.setdefault('not in a car: %08X' % w, 0); seen['not in a car: %08X' % w] += 1
                break
            for w in [w for w in words if 0 <= w - best[1] < 0x4000]:
                k = what(w - best[1]); seen[k] = seen.get(k, 0) + 1; words.remove(w)
for k, n in sorted(seen.items(), key=lambda x: -x[1])[:60]: print('%5d %s' % (n, k))
