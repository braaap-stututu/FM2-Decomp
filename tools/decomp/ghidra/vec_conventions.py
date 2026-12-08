"""Calling conventions for indirect calls with vector arguments (8 Dec): one per set of vector registers the call sites
pass (callsites.py --vectors), added to the Xenon language's compiler spec (ppc_64_32.cspec) after the default one.

  python3 -I tools/decomp/ghidra/vec_conventions.py <callsites-vec.txt> [ghidra dir]

A call-site override (ApplyCallOverridesFm2.java) is a function definition: its parameters go where a calling
convention puts them, and the default convention has no vector registers. Convention fm2v_0_13 is the default one with
16-byte entries for v0 and v13 first, so a definition with two 16-byte parameters then the integers and floats passes
exactly v0, v13 and those. Names: v0-v31 are vs32-vs63 in this language, v32-v127 are v32-v127 (ApplyVecParamsFm2).
Rerunnable: it removes the fm2v_ conventions it added before; the first run keeps the original as .orig.
"""
import os, re, shutil, sys


def reg(n):
    return 'vs%d' % (n + 32) if n < 32 else 'v%d' % n


def main(argv):
    sets = set()
    for line in open(argv[1]):
        v = tuple(int(t[1:]) for t in line.split()[2:] if t.startswith('v'))
        if v:
            sets.add(v)
    ghidra = argv[2] if len(argv) > 2 else os.environ.get('GHIDRA', os.path.expanduser('~/.local/opt/ghidra_12.2_PUBLIC'))
    path = os.path.join(ghidra, 'Ghidra', 'Processors', 'PowerPC', 'data', 'languages', 'ppc_64_32.cspec')
    if not os.path.exists(path + '.orig'):
        shutil.copy(path, path + '.orig')
    s = open(path).read()
    s = re.sub(r'\n  <prototype name="fm2v_[^"]*".*?</prototype>', '', s, flags=re.S)
    m = re.search(r'    <prototype name="__stdcall".*?</prototype>', s, re.S)
    base = m.group(0)
    out = []
    for v in sorted(sets):
        name = 'fm2v_' + '_'.join(map(str, v))
        pent = ''.join('        <pentry minsize="16" maxsize="16">\n          <register name="%s"/>\n        </pentry>\n' % reg(n)
                       for n in v)
        # entries go by storage class (Ghidra refuses another order): the floats, then these with the integers,
        # ahead of r3 (a 16-byte parameter takes the first that fits, which r3-r10 (8 bytes at most) don't)
        r3 = '        <pentry minsize="1" maxsize="8" extension="sign">\n          <register name="r3"/>'
        assert r3 in base
        p = base.replace('name="__stdcall"', 'name="%s"' % name, 1).replace(r3, pent + r3, 1)
        out.append('\n' + re.sub(r'^    ', '  ', p, flags=re.M))
    s = s.replace('  </default_proto>\n', '  </default_proto>\n' + ''.join(out), 1)
    open(path, 'w').write(s)
    print('%d vector conventions -> %s' % (len(sets), path))


if __name__ == '__main__':
    main(sys.argv)
