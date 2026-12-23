#!/usr/bin/env python3
"""The AI's data files (Media/AI: .geo .seg .irt .pit .bin .nn): a list of named fields in text, then their numbers.

  mlp.py <file>...        the fields of each, and their first numbers
In code: read(path) -> {name: (type, rows, columns, [numbers])}; write(path, fields) makes such a file."""
import re, struct, sys
SIZES = {'float': 'f', 'double': 'd', 'int': 'i', 'int32': 'i', 'uint32': 'I', 'int8': 'b', 'uint8': 'B', 'char': 'c', 'int16': 'h', 'uint16': 'H', 'bool': 'B'}
FIELD = re.compile(rb'([^:\n]+):(\w+):(\d+):(\d+):\s*(\d+)\n')
def read(path):
    b = open(path, 'rb').read(); end = b.index(b'MLPDataEnd:'); out = {}
    for m in FIELD.finditer(b[b.index(b'\n') + 1:end]):
        name, kind, rows, cols, at = m[1].decode(), m[2].decode(), int(m[3]), int(m[4]), int(m[5])
        c = SIZES[kind]; v = struct.unpack_from(f'>{rows * cols}{c}', b, at)
        out[name] = (kind, rows, cols, b''.join(v).split(b'\0')[0].decode() if c == 'c' else list(v))
    return out
def write(path, fields):
    data = []
    for name, (kind, rows, cols, v) in fields.items():
        c = SIZES[kind]; data.append(v.encode().ljust(rows * cols, b'\0') if c == 'c' else struct.pack(f'>{rows * cols}{c}', *v))
    head = lambda at: b'MLPDataStart:\n' + b''.join(b'%s:%s:%d:%d:%9d\n' % (n.encode(), k.encode(), r, c, a) for (n, (k, r, c, _)), a in zip(fields.items(), at)) + b'MLPDataEnd:\n'
    size = len(head([0] * len(data))); at = []
    for d in data: at.append(size); size += len(d)
    open(path, 'wb').write(head(at) + b''.join(data))
if __name__ == '__main__':
    for p in sys.argv[1:]:
        print('==', p)
        for n, (k, r, c, v) in read(p).items(): print(f'  {n}: {k} {r}x{c}', v[:6] if isinstance(v, list) else repr(v))
