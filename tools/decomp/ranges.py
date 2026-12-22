#!/usr/bin/env python3
"""Which sides of the readable model's selects, clamps and ramps no checked call has taken.

  ranges.py <fm2.log>...     logs of check runs of a model build (guest.cpp's "model side" lines), taken together

A check passing says nothing about these: 22 Dec, wrong limits in brakes and wheel_inertia went unnoticed for a race."""
import re, sys, pathlib
SRC = pathlib.Path(__file__).resolve().parents[2] / 'src/physics'
CALL = re.compile(r'(?<![\w.])(IF|Select|AtMost|AtLeast|Clamp|Ramp) ?\(')
PARTS = {'Clamp': {1: ('over', 'under or in'), 2: ('in or over', 'under')},
         'Ramp': {1: ('past the end', 'before it'), 2: ('before the start', 'past it')},
         'IF': {0: ('true', 'false')}, 'AtMost': {0: ('limited', 'free')}, 'AtLeast': {0: ('free', 'limited')}, 'Select': {0: ('first', 'second')}}
seen = {}
for f in sys.argv[1:]:
    for m in re.finditer(r'model side: (\S+?):(\d+):(\d+) part (\d+) (first|second)', open(f, errors='replace').read()):
        seen.setdefault((m[1], int(m[2]), int(m[3])), set()).add((int(m[4]), m[5]))
total = done = 0
for p in sorted([*SRC.glob('*.cpp'), *SRC.glob('*.h')]):
    if p.name in ('guest.cpp', 'guest.h'):
        continue
    lines = p.read_text().splitlines()
    for n, line in enumerate(lines, 1):
        code = line.split('//')[0]
        if re.search(r'inline float (Pick|Select|AtMost|AtLeast|Clamp|Ramp)\(', code) or 'Place at' in code or ', at, ' in code:
            continue # (mathf.h's own definitions)
        for m in CALL.finditer(code):
            if m[1] == 'IF': # noted at its closing bracket
                depth, y, x = 1, n, m.end()
                while depth:
                    c = lines[y - 1][x:x + 1]
                    if not c:
                        y, x = y + 1, 0
                        continue
                    depth += (c == '(') - (c == ')')
                    x += 1
                got = seen.get((p.name, y, x), set())
            else: # noted at the name
                got = seen.get((p.name, n, m.start() + 1), set())
            missing = [w for part, names in PARTS[m[1]].items() for side, w in zip(('first', 'second'), names)
                       if (part, side) not in got]
            sides = 2 * len(PARTS[m[1]])
            total += sides
            done += sides - len(missing)
            if missing:
                print('%s:%d %s: %s   | %s' % (p.name, n, m[1], 'never ran' if len(missing) == sides else
                                               'never ' + ', '.join(missing), line.strip()[:110]))
print('%d of %d sides taken' % (done, total))
