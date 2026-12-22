"""The game's own names for its car data: python3 -I tools/decomp/dbnames.py > names.tsv
Its loaders read each database column by name (std::string::assign_cstr(tmp, "SteerMaxAngle"), a virtual call, a store
through a parameter). Prints loader, offset in the structure it fills, type, name."""
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
IMG = open(os.path.join(ROOT, 'out', 'tu4', 'image.bin'), 'rb').read()


def cstr(a):
    o = a - 0x82000000
    return IMG[o:IMG.index(b'\0', o)].decode('latin1')


for line in open(os.path.join(ROOT, 'out', 'lift-info23', 'info.jsonl')):
    d = json.loads(line)
    c = d.get('c') or ''
    if 'assign_cstr' not in c:
        continue
    c = re.sub(r'\s+', ' ', c)
    ptr = {m.group(1): m.group(2) for m in re.finditer(r'(\w+) \*(param_r\d+)[,)]', c.split('{')[0])}
    size = {m[1]: {'float': 4, 'int': 4, 'uint': 4, 'undefined4': 4, 'char': 1, 'byte': 1, 'undefined1': 1, 'undefined': 1,
                   'short': 2, 'ushort': 2, 'undefined2': 2, 'double': 8}.get(m[0], 1)
            for m in re.findall(r'(\w+) \*(param_r\d+)[,)]', c.split('{')[0])}
    parts = re.split(r'assign_cstr\(', c)[1:]
    for p in parts:
        m = re.match(r'[^,]*, ?(?:s_\w*?_|&DAT_|\(char \*\)0x)(82[0-9a-f]{6})', p)
        if not m:
            continue
        name = cstr(int(m.group(1), 16))
        found = None
        for s in re.finditer(r"(?:^|; |\} |\{ )(\*\((\w+) \*\)\((param_r\d+) \+ (0x[0-9a-f]+|\d+)\)|\*\((\w+) \*\)(param_r\d+)|(param_r\d+)\[(0x[0-9a-f]+|\d+)\]|\*(param_r\d+)) = ([^;]*);", p):
            if s.group(3):
                found = (s.group(3), int(s.group(4), 0) * size.get(s.group(3), 1), s.group(2))
            elif s.group(6):
                found = (s.group(6), 0, s.group(5))
            elif s.group(7):
                found = (s.group(7), int(s.group(8), 0) * size.get(s.group(7), 1), 'float')
            else:
                found = (s.group(9), 0, 'float')
            break
        print(d['addr'], found[0] if found else '-', '0x%X' % found[1] if found else '-', found[2] if found else '-', ' '.join(name.split()), sep='\t')
