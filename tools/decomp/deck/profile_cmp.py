"""Compare two profile.sh outputs per guest function (sub_X, __imp__sub_X and lifted_X summed).
   python3 -I profile_cmp.py <a.tsv> <b.tsv> [kept addresses file] [frames in a] [frames in b]
Without frame counts the raw samples are compared; L marks a function in the kept set. Compare like stretches only:
loading screens run at ~350 fps and builds can load at different speeds (see docs/decomp-status.md, 29 Nov)."""
import collections, re, sys
def load(p):
    d = collections.Counter()
    for l in open(p):
        if l.startswith('#'): continue
        c, s = l.rstrip('\n').split('\t', 1)
        m = re.search(r'(?:__imp__sub_|lifted_|sub_)([0-9A-F]{8})', s)
        d[m.group(1) if m else s] += int(c)
    return d
A, B = load(sys.argv[1]), load(sys.argv[2])
kept = set(open(sys.argv[3]).read().split()) if len(sys.argv) > 3 else set()
fa, fb = (float(sys.argv[4]), float(sys.argv[5])) if len(sys.argv) > 5 else (1.0, 1.0)
print('total a %.1f b %.1f' % (sum(A.values()) / fa, sum(B.values()) / fb))
for d, k in sorted(((A[k] / fa - B[k] / fb, k) for k in set(A) | set(B)), reverse=True)[:30]:
    print('%+10.2f %-50s a %10.2f b %10.2f %s' % (d, k[:50], A[k] / fa, B[k] / fb, 'L' if k in kept else ''))
