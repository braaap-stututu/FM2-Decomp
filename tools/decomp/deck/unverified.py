"""The lifted functions a check round still needs to check: all of <lift set>'s, minus those the ledger has verified
(called, never differing, every branch covered). For FM2_LIFT_ENABLE in check runs (routes.sh), so a round spends its
time on these and the check build runs faster (4 Dec 2026).

  python3 -I tools/decomp/deck/unverified.py <lift set> <ledger.tsv> <out list>
"""
import glob, os, re, sys

target, ledger, out = sys.argv[1:4]
lifted = set()
for f in glob.glob(os.path.join(target, 'lift_*.cpp')):
    lifted |= set(re.findall(r'static \w+ lifted_([0-9A-F]{8})\(', open(f, errors='replace').read()))
done = set()
for line in open(ledger):
    f = line.rstrip('\n').split('\t')
    if f[0] == 'address':
        continue
    calls, wrong, branches, covered = int(f[1]), int(f[2]), int(f[5]), int(f[6], 16)
    judged = calls - int(f[8]) - int(f[9])
    if judged > 0 and not wrong and f[4] not in ('big', 'escaped') and covered == (1 << branches) - 1:
        done.add(f[0])
todo = sorted(lifted - done)
open(out, 'w').write('\n'.join(todo) + '\n')
print('unverified: %d of %d lifted (%d verified)' % (len(todo), len(lifted), len(lifted & done)))
