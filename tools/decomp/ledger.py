"""The check evidence for each lifted function, kept for as long as its code stays the same (4 Dec 2026).

  python3 -I tools/decomp/ledger.py <lift set> <ledger.tsv> <set>:<check file glob> [<set>:<glob> ...]

Rebuilds <ledger.tsv> for the functions of <lift set> (the code that will be checked and kept): every check line from
the given rounds is added for a function whose lifted body in that round's set is the same as in <lift set> (a body
that changed since starts afresh). The ledger has the check files' own columns, so `lift.py --keep <ledger.tsv>` reads
it as one file. It replaces the rounds window with LIFT_STALE: evidence of unchanged code never expires, so rounds can
leave out the functions it already verified (FM2_LIFT_ENABLE: tools/decomp/deck/unverified.py).
"""
import glob
import hashlib
import os
import re
import sys


def bodies(d):
    """address -> hash of its lifted body and its check's terms (LiftStats: the return kind, the branch count and the
    registers compared after the call), so evidence gathered under other terms doesn't count (4 Dec: livein.py's
    read-back fix changed the registers compared for 289 functions)"""
    out = {}
    for f in sorted(glob.glob(os.path.join(d, 'lift_*.cpp'))):
        t = open(f, encoding='utf-8', errors='replace').read()
        terms = dict(re.findall(r'LiftStats s\(0x([0-9A-F]{8}), ([^)]*)\)', t))
        for m in re.finditer(r'static \w+ lifted_([0-9A-F]{8})\(.*?\n\}', t, re.S):
            # (the flush-mode switch-offs don't count: lift.py has put them before every scalar float statement since
            # 20 Dec, not only in functions with vector code, which only brings a body closer to the original's, which
            # always has them; evidence gathered without them stands)
            body = m.group(0).replace('ctx.fpscr.disableFlushMode(); ', '')
            out[m.group(1)] = hashlib.sha1((body + terms.get(m.group(1), '')).encode()).hexdigest()
    return out


def main(argv):
    target, ledger, rounds = argv[1], argv[2], argv[3:]
    now = bodies(target)
    acc = {}  # address -> [calls, wrong, void_r3, what, branches, covered, escaped_by, raced, unchecked]
    cache = {}
    used = 0
    # LEDGER_FORGET=<file of addresses>: their lines in archived check files (check-before*) don't count, so they start
    # afresh in the current round (10 Dec: functions whose only differences were a NaN's sign, which the check no
    # longer counts)
    forget = set(open(os.environ['LEDGER_FORGET']).read().split()) if os.environ.get('LEDGER_FORGET') else set()
    # a token upto=N in the file: only archives check-beforeK with K <= N are ignored for them (11 Dec: the evidence
    # of the clean rounds from N on must count, or round 98 dropped the 20 functions round 97's clean recheck kept)
    upto = next((int(t[5:]) for t in forget if t.startswith('upto=')), None)
    # a token ADDR=N: the same for that function alone (21 Dec: failures from when a callee was still lifted wrong; the
    # hash covers a function's own body, so fixing 82575A60 left 82665208's 96,138 stale failures in place)
    own = {t.split('=')[0]: int(t.split('=')[1]) for t in forget if re.fullmatch(r'[0-9A-F]{8}=\d+', t)}
    for spec in rounds:
        setdir, pattern = spec.split(':', 1)
        if setdir not in cache:
            cache[setdir] = bodies(setdir)
        then = cache[setdir]
        for path in sorted(glob.glob(pattern)):
            for line in open(path):
                f = line.rstrip('\n').split('\t')
                if f[0] == 'address' or len(f) < 10:
                    continue
                a = f[0]
                if a not in now or then.get(a) != now[a]:
                    continue
                if (a in forget or a in own) and 'check-before' in path:
                    m = re.search(r'check-before(\d+)', path)
                    if a in own and m and int(m.group(1)) <= own[a]:
                        continue
                    if a in forget and (upto is None or (m and int(m.group(1)) <= upto)):
                        continue
                e = acc.setdefault(a, [0, 0, 0, '', 0, 0, '', 0, 0])
                e[0] += int(f[1]); e[1] += int(f[2]); e[2] += int(f[3])
                e[3] = e[3] or f[4]
                e[4] = int(f[5]); e[5] |= int(f[6], 16)
                e[6] = e[6] or f[7]
                e[7] += int(f[8]); e[8] += int(f[9])
                used += 1
    with open(ledger, 'w') as out:
        out.write('address\tcalls\twrong\tvoid_r3\twhat\tbranches\tcovered\tescaped_by\traced\tunchecked\n')
        for a in sorted(acc):
            e = acc[a]
            out.write('%s\t%d\t%d\t%d\t%s\t%d\t%X\t%s\t%d\t%d\n' % (a, e[0], e[1], e[2], e[3], e[4], e[5], e[6], e[7], e[8]))
    print('ledger: %d functions with evidence (of %d lifted), from %d check lines' % (len(acc), len(now), used))


if __name__ == '__main__':
    main(sys.argv)
