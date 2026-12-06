"""Physics parameter fields: which struct offset each gamedb.slt column / PhysicsSettings.ini key is loaded into.
The loaders (one per table: aero 825AEAB8, springs 825AFB20, tyre compound 825B3028, ...) build a column-name string
(sub_821E28D0, r4 = the name), read the value through the row's vtable and store it; the store after each name is its
field. From the lifted loaders, so only lifted ones are mapped. Idea from shift-engine (arcanite24, FH1), whose
reader names the same columns (6 Dec: only names taken, no code).
  physfields.py <lift set dir> [gamedb.slt] [PhysicsSettings.ini] -> out/decomp/physfields.tsv (loader, base, off,
  type, name)
"""
import glob, json, os, re, sqlite3, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GAME = os.path.join(os.path.dirname(ROOT), 'FM2-ReGPU', 'game', 'Media')
lift = sys.argv[1]
db = sys.argv[2] if len(sys.argv) > 2 else os.path.join(GAME, 'DB', 'gamedb.slt')
ini = sys.argv[3] if len(sys.argv) > 3 else os.path.join(GAME, 'physics', 'PhysicsSettings.ini')
img = open(os.path.join(ROOT, 'out', 'tu4', 'image.bin'), 'rb').read()
def string_at(a):
    o = a - 0x82000000
    if not 0 <= o < len(img): return None
    e = img.find(b'\0', o, o + 256)
    s = img[o:e]
    return s.decode() if s and all(32 <= c < 127 for c in s) else None
g = sqlite3.connect('file:%s?mode=ro' % db, uri=True)
cols = set()
for (t,) in g.execute("select name from sqlite_master where type='table'"):
    cols |= {r[1] for r in g.execute('pragma table_info("%s")' % t)}
keys = {l.split()[0] for l in open(ini, errors='replace') if l.split() and l[0] not in ';[#'}
x = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'xrefs.json')))
loaders = {a for a, f in x.items() if sum(t in cols or t in keys for t in f['strings']) >= 3}
NAME = re.compile(r'ctx\.r4\.u64 = uint64_t\(uint64_t\(0x([0-9A-F]{8})u\)\);[^;]*;\s*sub_821E28D0')
STORE = re.compile(r'lift::Store<(\w+)>\(base, (?:uint32_t\()*(v_\w+)(?: \+ int64_t\(int32_t\(0x([0-9a-f]+)u\)\) \* (\d+)| \+ int32_t\(0x([0-9a-f]+)u\)| \+ int64_t\(int32_t\(0x([0-9a-f]+)u\)\))?')
out = []
for f in glob.glob(os.path.join(lift, 'lift_*.cpp')):
    src = open(f).read()
    for m in re.finditer(r'static \w+ lifted_([0-9A-F]{8})\((.*?)\n}\n', src, re.S):
        if m.group(1) not in loaders: continue
        body = m.group(2)
        for n in NAME.finditer(body):
            name = string_at(int(n.group(1), 16))
            if not name or not (name in cols or name in keys): continue
            nxt = NAME.search(body, n.end())
            s = STORE.search(body, n.end(), nxt.start() if nxt else len(body))
            if not s: continue
            t, v = s.group(1), s.group(2)
            off = int(s.group(3), 16) * int(s.group(4)) if s.group(3) else int(s.group(5) or s.group(6) or '0', 16)
            out.append((m.group(1), v, off, t, name))
out.sort()
os.makedirs(os.path.join(ROOT, 'out', 'decomp'), exist_ok=True)
with open(os.path.join(ROOT, 'out', 'decomp', 'physfields.tsv'), 'w') as fo:
    for r in out: fo.write('%s\t%s\t0x%X\t%s\t%s\n' % r)
print('%d fields from %d loaders (%d loader-like functions)' % (len(out), len({r[0] for r in out}), len(loaders)))
