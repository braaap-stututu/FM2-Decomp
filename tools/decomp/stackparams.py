"""Stack arguments of direct calls: for each callee, the stack slots (r1+0x50 and up: the ninth integer argument on)
its callers store right before calling it (lift.call_setup's rule), for ghidra/ApplyStackParamsFm2.java:

  python3 -I tools/decomp/stackparams.py > out/decomp/stackparams.txt     (lines "CALLEE s84 s92 ...", decimal offsets)

Ghidra's C drops them (the callee's parameters, from livein.py, are registers only), and lift.py refuses a call that
drops one ("call drops a stack argument": 27 physics functions on 3 Dec).
"""
import collections, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lift  # noqa: E402
from ppcdir import ppc_tu4  # noqa: E402

slots = collections.defaultdict(set)
ppc = ppc_tu4(lift.ROOT)
for f in sorted(os.listdir(ppc)):
    if f.startswith('ppc_recomp.') and f.endswith('.cpp'):
        t = open(os.path.join(ppc, f), encoding='utf-8', errors='replace').read()
        for m in re.finditer(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\) \{(.*?)\n\}', t, re.S):
            for target, regs in lift.call_setup(m.group(2)).items():
                if isinstance(target, int):
                    slots[target] |= {r for r in regs if r[0] == 's'}
n = 0
for a in sorted(slots):
    if slots[a]:
        print('%08X %s' % (a, ' '.join(sorted(slots[a], key=lambda r: int(r[1:])))))
        n += 1
print('%d callees with stack arguments' % n, file=sys.stderr)
