# Functions whose lifted body differs between two lift sets: funcdiff.py <dirA> <dirB> -> addresses (also new ones in B)
import sys, glob, re, os
def bodies(d):
    out = {}
    for f in sorted(glob.glob(os.path.join(d, 'lift_*.cpp'))):
        cur = None
        for line in open(f):
            m = re.match(r'static \w+ lifted_([0-9A-F]{8})\(', line)
            if m:
                cur = m.group(1); out[cur] = []
            if cur:
                out[cur].append(line)
    return {k: ''.join(v) for k, v in out.items()}
a, b = bodies(sys.argv[1]), bodies(sys.argv[2])
for k in sorted(b):
    if k in a and a[k] != b[k]:  # new ones have no older checks to go stale
        print(k)
