"""Return types for the indirect call-site overrides (9 Dec): ApplyCallOverridesFm2 declared every call site's callee
as returning undefined4 (r3), so Ghidra re-inferred float-returning functions that end in a virtual call (82666B38:
its f1 result) as returning an int, and their callers read r3 (8266AA18, the integration: wrong on every call).

  python3 -I tools/decomp/callrets.py <callsites.txt> <info.jsonl from before the overrides> > callsites-ret.txt

Each "CALLER SITE regs..." line gets a token ret=f (the code after the call reads f1 first), ret=r (r3 first) or ret=v
(neither: writes them first); a call followed by the function's return without either reads the function's own return
register from the earlier info (f1 -> f, r3 -> r, none -> v).
"""
import json, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lift  # noqa: E402
from ppcdir import ppc_tu4  # noqa: E402

READ_F1 = re.compile(r'ctx\.f1\.\w+(?!\s*=[^=])')
WRITE_F1 = re.compile(r'^\s*ctx\.f1\.\w+\s*=[^=]')
READ_R3 = re.compile(r'ctx\.r3\.\w+(?!\s*=[^=])')
WRITE_R3 = re.compile(r'^\s*ctx\.r3\.\w+\s*=[^=]')


def after(lines, i):
    """what the code after line i does first with f1 / r3: 'f', 'r', 'v' (writes), 'ret' (returns), '?' """
    for line in lines[i + 1:i + 80]:
        s = line.strip()
        if s.startswith('//'):
            continue
        if WRITE_F1.match(s) and WRITE_R3.match(s):
            return 'v'
        if READ_F1.search(s) and not WRITE_F1.match(s):
            return 'f'
        if READ_R3.search(s) and not WRITE_R3.match(s):
            return 'r'
        if WRITE_F1.match(s) or WRITE_R3.match(s):
            continue  # one written: keep looking for a read of the other
        if s.startswith('return') or 'PPC_CALL_INDIRECT_FUNC' in s or re.search(r'\bsub_[0-9A-F]{8}\(ctx, base\)', s):
            return 'ret' if s.startswith('return') else 'v'
        if re.match(r'(goto |if \(|loc_[0-9A-F]+:)', s):
            return '?'
    return '?'


def main():
    sites = [l.split() for l in open(sys.argv[1]) if len(l.split()) >= 3]
    rets = {}
    for l in open(sys.argv[2]):
        d = json.loads(l)
        st = (d.get('ret') or {}).get('storage', '')
        rets[d['addr']] = 'f' if st.startswith('f1') else 'r' if st.startswith('r3') else 'v'
    want = {p[0] for p in sites}
    ppc = ppc_tu4(lift.ROOT)
    bodies = {}
    for f in sorted(os.listdir(ppc)):
        if f.startswith('ppc_recomp.') and f.endswith('.cpp'):
            t = open(os.path.join(ppc, f), encoding='utf-8', errors='replace').read()
            for m in re.finditer(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\) \{(.*?)\n\}', t, re.S):
                if m.group(1) in want:
                    bodies[m.group(1)] = m.group(2).split('\n')
    symbols = json.load(open(os.path.join(lift.ROOT, 'out', 'decomp', 'symbols.json')))
    img = open(os.path.join(lift.ROOT, 'out', 'tu4', 'image.bin'), 'rb').read()
    order = {}
    for a in want:
        if a in symbols and a in bodies:
            st, size = int(a, 16), symbols[a]['size']
            bl = [st + i for i in range(0, size, 4) if struct.unpack_from('>I', img, st + i - lift.IMAGE_BASE)[0] == 0x4E800421]
            idx = [i for i, line in enumerate(bodies[a]) if 'PPC_CALL_INDIRECT_FUNC' in line]
            if len(bl) == len(idx):
                order[a] = dict(zip(bl, idx))
    n = {'f': 0, 'r': 0, 'v': 0}
    for p in sites:
        p = [t for t in p if not t.startswith('ret=')]
        i = order.get(p[0], {}).get(int(p[1], 16))
        k = after(bodies[p[0]], i) if i is not None else '?'
        if k in ('ret', '?'):
            k = rets.get(p[0], 'r') if k == 'ret' else 'r'
        n[k] += 1
        print(' '.join(p + ['ret=' + k]))
    print('returns: %s' % n, file=sys.stderr)


if __name__ == '__main__':
    main()
