#!/usr/bin/env python3
"""The differences altered-state checks found (FM2_LIFT_FUZZ), with addresses as offsets in the car and its wheels.

  altered.py [-a] <fm2.log>...    -a: also those that set a wheel's surface to one there may not be (garbage in, garbage out)"""
import re, sys
every = '-a' in sys.argv
count = shown = 0
for f in [a for a in sys.argv[1:] if a != '-a']:
    for l in open(f, errors='replace'):
        m = re.search(r'lift: (\w+) altered state differs: r3 (\w+) r4 (\w+); changed(.*?); (\d+) words original/lifted(.*)', l)
        if not m:
            continue
        count += 1
        car = int(m[2], 16)
        def name(a):
            d = int(a, 16) - car
            if not 0 <= d < 0x4000:
                return a
            return 'w%d+%X' % ((d - 0x11D0) // 0x3C0, (d - 0x11D0) % 0x3C0) if 0x11D0 <= d < 0x20D0 else 'car+%X' % d
        changes = re.findall(r'(\w{8}):(\w{8})>(\w{8})', m[4])
        if not every and any(re.match(r'w\d\+120$', name(a)) and b[2:4] != c[2:4] for a, b, c in changes):
            continue
        shown += 1
        print(m[1], '|', ' '.join('%s:%s>%s' % (name(a), b, c) for a, b, c in changes) + (' f1' if ' f1' in m[4] else ''), '|',
              ' '.join(name(a) + ':' + v for a, v in re.findall(r'(\w{8}):(\w{8}/\w{8})', m[6])), '| returns' if 'returns' in m[6] else '')
print('%d logged, %d shown' % (count, shown))
