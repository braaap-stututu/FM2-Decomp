"""The physics step's order from a call trace (coverage build, FM2_CALLTRACE_AT: every call in order with its thread).

  python3 -I tools/decomp/calltrace.py <calltrace.tsv> [kept list] [--all]

Finds the thread that calls CCarDynamics::vf261 (the start of one car's substep, 8 Dec), cuts its calls into substeps
at each vf261, and prints the most common substep's sequence with runs collapsed and repeated blocks (the four wheels)
folded, each function marked K (kept: verified lifted code) or - . --all prints every distinct substep shape.
"""
import collections, json, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
START = 'CCarDynamics::vf261@4E0'


def main(argv):
    s = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'symbols.json')))
    kept = set(open(argv[2]).read().split()) if len(argv) > 2 and not argv[2].startswith('--') else set()
    nm = lambda a: s.get(a, {}).get('name', 'sub_' + a)
    rows = [l.split() for l in open(argv[1]) if l.strip()]
    threads = collections.defaultdict(list)
    for a, t in rows:
        threads[t].append(a)
    t, calls = max(threads.items(), key=lambda kv: sum(nm(a) == START for a in kv[1]))
    at = [i for i, a in enumerate(calls) if nm(a) == START]
    steps = [tuple(calls[a:b]) for a, b in zip(at, at[1:]) if 2 < b - a < 1000]
    shapes = collections.Counter(steps)
    print('thread %s: %d calls, %d substeps (%s), %d shapes' % (t, len(calls), len(steps), START, len(shapes)))
    for shape, n in (shapes.most_common() if '--all' in argv else shapes.most_common(1)):
        print('\n%d substeps of %d calls:' % (n, len(shape)))
        out, prev, k = [], None, 0
        for a in shape + (None,):
            if a == prev:
                k += 1
                continue
            if prev:
                out.append('%s %s%s' % ('K' if prev in kept else '-', nm(prev), ' x%d' % k if k > 1 else ''))
            prev, k = a, 1
        # fold a block repeated back to back (the wheels)
        i = 0
        while i < len(out):
            for w in range(2, 40):
                blk = out[i:i + w]
                r = 1
                while out[i + r * w:i + (r + 1) * w] == blk:
                    r += 1
                if r >= 2 and len(blk) == w:
                    print('  [%d times:' % r)
                    for x in blk:
                        print('     ' + x)
                    print('  ]')
                    i += r * w
                    break
            else:
                print('  ' + out[i])
                i += 1
    every = {a for st in steps for a in st}
    print('\nfunctions in the substeps: %d, kept %d' % (len(every), len(every & kept)))
    if os.environ.get('STEP_LIST'):  # the substep's functions: the core of the handling model
        open(os.environ['STEP_LIST'], 'w').write('\n'.join(sorted(every)) + '\n')


if __name__ == '__main__':
    main(sys.argv)
