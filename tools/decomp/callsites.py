"""Indirect call sites whose Ghidra C drops arguments (lift.py's "call drops an argument ... to indirect"), with the
argument registers the original sets up for each (integer slots, then floats), for ghidra/ApplyCallOverridesFm2.java:

  python3 -I tools/decomp/callsites.py <lift reasons.tsv> [--vectors] > out/decomp/callsites.txt   (lines "CALLER CALLSITE r3 r4 ...")

Ghidra decompiles a virtual call with only the arguments it can see in its own model of the vtable slot (often just
`this`), and the C then lacks the values the original passes; a call-site signature override makes it pass them all.
Each bctrl in a function is matched to its recompiled call (the same order: XenonRecomp emits one indirect call per
bctrl), and its arguments come from lift.call_setup's rules, per call. Calls with vector arguments are left out.
"""
import json, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lift  # noqa: E402
from ppcdir import ppc_tu4  # noqa: E402

ROOT = lift.ROOT


def per_call(body):
    """[(argument registers, stack slots)] for each indirect call in order, by lift.call_setup's rules"""
    out = []
    # call_setup merges the calls of a target; run it on the body cut at each indirect call instead
    lines = body.split('\n')
    start = 0
    for i, line in enumerate(lines):
        if 'PPC_CALL_INDIRECT_FUNC' in line:
            seg = '\n'.join(lines[start:i + 1])
            regs = lift.call_setup(seg).get('indirect', set())
            out.append(regs)
            start = i + 1
    return out


# --vectors (8 Dec): only the call sites with vector arguments, their vector registers last ("v0 v13"); each set of
# vector registers needs its own calling convention in the cspec (install_xenon.py VEC_CONVENTIONS, named fm2v_0_13),
# as a call-site override can't place a parameter in a register the default convention has no entry for
VECTORS = '--vectors' in sys.argv


def main():
    want = set()
    for l in open(sys.argv[1]):
        p = l.rstrip('\n').split('\t')
        if len(p) > 1 and p[1].startswith('call drops an argument') and p[1].endswith(' to indirect'):
            want.add(p[0])
    symbols = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'symbols.json')))
    img = open(os.path.join(ROOT, 'out', 'tu4', 'image.bin'), 'rb').read()
    ppc = ppc_tu4(ROOT)
    bodies = {}
    for f in sorted(os.listdir(ppc)):
        if f.startswith('ppc_recomp.') and f.endswith('.cpp'):
            t = open(os.path.join(ppc, f), encoding='utf-8', errors='replace').read()
            for m in re.finditer(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\) \{(.*?)\n\}', t, re.S):
                if m.group(1) in want:
                    bodies[m.group(1)] = m.group(2)
    n = skipped = 0
    for a in sorted(want):
        if a not in bodies or a not in symbols:
            skipped += 1
            continue
        start, size = int(a, 16), symbols[a]['size']
        sites = [start + i for i in range(0, size, 4)
                 if struct.unpack_from('>I', img, start + i - lift.IMAGE_BASE)[0] == 0x4E800421]  # bctrl
        calls = per_call(bodies[a])
        if len(sites) != len(calls):
            skipped += 1
            continue
        for site, regs in zip(sites, calls):
            ints = sorted((r for r in regs if r[0] == 'r'), key=lambda r: int(r[1:]))
            floats = sorted((r for r in regs if r[0] == 'f'), key=lambda r: int(r[1:]))
            vecs = sorted((r for r in regs if r[0] == 'v'), key=lambda r: int(r[1:]))
            if any(r[0] == 's' for r in regs) or bool(vecs) != VECTORS:
                continue
            # a call with no argument set up before it still passes r3 (a virtual call's `this`, live since entry):
            # Ghidra's `(**(code **)(*param_r3 + 0x30))()` then drops it, and lift.py trusts a function's indirect
            # calls only when every bctrl has an override (7 Dec: 82588140, ...)
            if not (ints or floats):
                ints = ['r3']
            # A float argument takes an integer slot too (r3, f1, r5 is int, float, int: 38 call sites; r3, f1-f3, r7
            # 6), but Ghidra's convention for this language keeps the two lists apart: every integer slot up to the
            # last integer argument is given (the float ones as unused integers), then the floats.
            top = int(ints[-1][1:]) if ints else 2
            nf = int(floats[-1][1:]) if floats else 0
            print('%s %08X %s' % (a, site, ' '.join(['r%d' % i for i in range(3, top + 1)] + ['f%d' % i for i in range(1, nf + 1)] + vecs)))
            n += 1
    print('%d call sites; %d functions skipped (no body, or bctrl and calls not matched)' % (n, skipped), file=sys.stderr)


if __name__ == '__main__':
    main()
