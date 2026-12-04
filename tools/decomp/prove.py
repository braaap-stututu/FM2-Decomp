"""Proves lifted functions equal to the recompiled originals with z3, for every input (4 Dec 2026): branch coverage
then no longer matters for them. The prototype takes functions without calls or loops.

  <venv with z3-solver>/bin/python -I tools/decomp/prove.py <lift.ll> <recomp.ll> <lift source .cpp> <ADDR> [<ADDR> ...]

Both .ll files are clang's -O2 IR of a lift_NNN.cpp (with its lifted_ functions made non-static, noinline) and of the
ppc_recomp file holding the originals, both built WITHOUT FM2_STORE_LOG (no shadow hooks). Each function is run
symbolically over every path of its (acyclic) CFG on the same inputs (the PPCContext bytes and the guest memory
bytes); then z3 looks for inputs where the two leave a different guest memory (outside the dead stack the checker
ignores too: [sp - 0x10000, sp + 0x60)), or a different r3.u32 / f1 (as the LiftStats return kind says) or out register
(its outs mask: r3-r10, f1-f13, registers a caller reads after the call). "proved"
means no such input exists; "differs" gives one; "unsupported" names the IR the translator doesn't take yet.
Same contract as lift.cpp's check: other registers (scratch ones) may differ.
"""
import re
import sys

import z3

CTX_R1, CTX_R3, CTX_F1 = 16, 0, 280


class Unsupported(Exception):
    pass


GLOBALS = {}


def parse_globals(path):
    """Constant byte-string globals (lookup tables such as VectorMaskL): their contents."""
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'(@"[^"]+"|@[\w.$]+) = .*global \[\d+ x i8\] c"(.*)"', line)
        if m:
            raw = re.sub(r'\\([0-9A-Fa-f]{2})', lambda k: chr(int(k.group(1), 16)), m.group(2))
            GLOBALS[m.group(1)] = [ord(c) for c in raw]


def parse_functions(path, want):
    """name -> (params, blocks: label -> [instruction lines]) for the defines whose name contains one of want."""
    out = {}
    cur = None
    for line in open(path, encoding='utf-8', errors='replace'):
        if line.startswith('define '):
            m = re.search(r'@("[^"]+"|[\w.$]+)\(', line)
            name = m.group(1).strip('"') if m else ''
            hit = [w for w in want if w in name]
            if hit:
                params = re.findall(r'(%\d+)(?=[,)])', line)
                entry = str(len(params))  # LLVM numbers the unnamed entry block after the parameters
                cur = (hit[0], name, params, {entry: []}, [entry], [])
            continue
        if cur is None:
            continue
        if line.startswith('}'):
            out.setdefault(cur[0], []).append((cur[1], cur[2], cur[3]))
            cur = None
            continue
        s = line.strip()
        if not s or s.startswith(';'):
            continue
        if cur[5] or (s.startswith('switch ') and s.endswith('[')):
            cur[5].append(s)  # a switch's cases, one per line, up to "]"
            if s == ']':
                cur[3][cur[4][0]].append(' '.join(cur[5]))
                cur[5].clear()
            continue
        lm = re.match(r'^([\w.]+):', s)
        if lm:
            cur[4][0] = lm.group(1)
            cur[3][lm.group(1)] = []
            continue
        cur[3][cur[4][0]].append(s.split(', !')[0])
    return out


def bits_of(t):
    v = re.fullmatch(r'<(\d+) x (\w+)>', t)
    if v:
        return int(v.group(1)) * bits_of(v.group(2))
    if t in ('float',):
        return 32
    if t in ('double',):
        return 64
    m = re.fullmatch(r'i(\d+)', t)
    if m:
        return int(m.group(1))
    raise Unsupported('type ' + t)


FP = {'float': z3.Float32(), 'double': z3.Float64()}
RNE = z3.RNE()
TY = r'(<[^>]+>|\S+)'  # an IR type: i32, double, <2 x i64>


class Run:
    """One symbolic run of one function."""

    def __init__(self, params, blocks, ctx, mem):
        self.params, self.blocks = params, blocks
        self.results = []  # (path condition, ctx array, mem array)
        self.ctx0, self.mem0 = ctx, mem

    def go(self):
        env = {self.params[0]: ('ptr', 'ctx', z3.BitVecVal(0, 64)), self.params[1]: ('ptr', 'mem', z3.BitVecVal(0, 64))}
        # the SSE control word: x86 float ops flush denormal inputs (DAZ, bit 6) and results (FTZ, bit 15) when set,
        # and the lifted VMX code and the recompiled code both switch it (ldmxcsr); both runs start from the same one
        self.walk(str(len(self.params)), None, env, {'ctx': self.ctx0, 'mem': self.mem0, 'mxcsr': z3.BitVec('mxcsr0', 32)},
                  z3.BoolVal(True), set())
        return self.results

    def walk(self, label, prev, env, regions, cond, seen):
        if label in seen:
            raise Unsupported('a loop')
        seen = seen | {label}
        env = dict(env)
        regions = dict(regions)
        for ins in self.blocks[label]:
            r = self.step(ins, env, regions, prev)
            if r is None:
                continue
            kind = r[0]
            if kind == 'dead':  # undefined behaviour: no run reaches it
                return
            if kind == 'ret':
                self.results.append((cond, regions['ctx'], regions['mem']))
                return
            if kind == 'br':
                self.walk(r[1], label, env, regions, cond, seen)
                return
            if kind == 'switch':
                x, cases, default = r[1], r[2], r[3]
                others = z3.BoolVal(True)
                for v, target in cases + [(None, default)]:
                    c = (x == v) if v is not None else others
                    if v is not None:
                        others = z3.And(others, x != v)
                    cc = z3.simplify(z3.And(cond, c))
                    if not z3.is_false(cc):
                        self.walk(target, label, env, regions, cc, seen)
                return
            if kind == 'cbr':
                c = z3.simplify(r[1])
                for want, target in ((True, r[2]), (False, r[3])):
                    cc = z3.simplify(z3.And(cond, c if want else z3.Not(c)))
                    if z3.is_false(cc):
                        continue
                    self.walk(target, label, env, regions, cc, seen)
                return
        raise Unsupported('block without a terminator')

    # values ------------------------------------------------------------------------------------------------------
    def val(self, tok, t, env):
        tok = tok.strip()
        if tok.startswith('%'):
            v = env[tok]
            return v
        if t == 'ptr' or tok.startswith('@'):
            if tok.startswith('@'):
                return ('ptr', 'g' + tok, z3.BitVecVal(0, 64))
            raise Unsupported('pointer constant ' + tok)
        if t in FP:
            if tok.startswith('f0x'):
                return z3.fpBVToFP(z3.BitVecVal(int(tok[3:], 16), bits_of(t)), FP[t])
            if tok.startswith('0x'):
                raw = int(tok, 16)
                if t == 'float':  # LLVM prints floats as doubles' bits
                    import struct
                    f = struct.unpack('>d', raw.to_bytes(8, 'big'))[0]
                    return z3.fpBVToFP(z3.BitVecVal(struct.unpack('>I', struct.pack('>f', f))[0], 32), FP[t])
                return z3.fpBVToFP(z3.BitVecVal(raw, 64), FP[t])
            if tok in ('poison', 'undef'):
                raise Unsupported('poison')
            return z3.FPVal(float(tok), FP[t])
        if tok == 'true':
            return z3.BoolVal(True)
        if tok == 'false':
            return z3.BoolVal(False)
        if tok in ('poison', 'undef'):
            raise Unsupported('poison')
        if t == 'i1':
            return z3.BoolVal(bool(int(tok)))
        return z3.BitVecVal(int(tok), bits_of(t))

    allocas = 0

    @staticmethod
    def daz(x, regions):
        on = z3.Extract(6, 6, regions['mxcsr']) == 1
        return z3.If(z3.And(on, z3.fpIsSubnormal(x)), z3.If(z3.fpIsNegative(x), z3.fpMinusZero(x.sort()), z3.fpPlusZero(x.sort())), x)

    @staticmethod
    def ftz(x, regions):
        on = z3.Extract(15, 15, regions['mxcsr']) == 1
        return z3.If(z3.And(on, z3.fpIsSubnormal(x)), z3.If(z3.fpIsNegative(x), z3.fpMinusZero(x.sort()), z3.fpPlusZero(x.sort())), x)

    def ptr(self, tok, env):
        tok = tok.strip()
        if tok.startswith('@'):
            return ('ptr', 'g' + tok, z3.BitVecVal(0, 64))
        return env[tok]

    def vecbv(self, tok, t, env):
        tok = tok.strip()
        if tok in ('poison', 'undef', 'zeroinitializer'):
            return z3.BitVecVal(0, bits_of(t))  # (poison lanes: any value; 0 is one of them)
        if tok.startswith('<') and tok.endswith('>'):
            vm = re.fullmatch(r'<(\d+) x (\w+)>', t)
            et = vm.group(2)
            items = [x.strip().split(' ', 1)[1] for x in tok[1:-1].split(',')]
            vals = [self.val(x, et, env) if x not in ('poison', 'undef') else (z3.FPVal(0.0, FP[et]) if et in FP else z3.BitVecVal(0, bits_of(et))) for x in items]
            return self.pack(vals, et)
        if tok.startswith('%'):
            return env[tok]
        raise Unsupported('vector constant ' + tok[:30])

    @staticmethod
    def bv(v):
        return z3.If(v, z3.BitVecVal(1, 1), z3.BitVecVal(0, 1)) if z3.is_bool(v) else v

    def region(self, regions, reg):
        if reg not in regions:
            if reg.startswith('g@'):
                init = GLOBALS.get(reg[1:])
                arr = z3.Array(reg, z3.BitVecSort(64), z3.BitVecSort(8))  # the same name in both runs: same contents
                if init is not None:
                    arr = z3.K(z3.BitVecSort(64), z3.BitVecVal(0, 8))
                    for i, b in enumerate(init):
                        arr = z3.Store(arr, z3.BitVecVal(i, 64), z3.BitVecVal(b, 8))
                regions[reg] = arr
            else:
                raise Unsupported('region ' + reg)
        return regions[reg]

    def load(self, regions, ptr, t):
        _, reg, off = ptr
        self.region(regions, reg)
        n = bits_of(t) // 8
        arr = regions[reg]
        bs = [z3.Select(arr, off + i) for i in range(n)]
        v = z3.Concat(*reversed(bs)) if n > 1 else bs[0]  # host order: little-endian
        if t in FP:
            return z3.fpBVToFP(v, FP[t])
        if t == 'i1':
            return z3.Extract(0, 0, v) == 1
        return v

    def store(self, regions, ptr, t, v):
        _, reg, off = ptr
        self.region(regions, reg)
        if t in FP:
            v = z3.fpToIEEEBV(v)
        v = self.bv(v)
        n = v.size() // 8
        arr = regions[reg]
        for i in range(n):
            arr = z3.Store(arr, off + i, z3.Extract(8 * i + 7, 8 * i, v))
        regions[reg] = arr

    # instructions ------------------------------------------------------------------------------------------------
    def step(self, ins, env, regions, prev):
        ins = re.sub(r' (?:syncscope\("[^"]*"\) )?(?:monotonic|acquire|release|acq_rel|seq_cst|unordered)(?=,)', '', ins)
        if ins.startswith('ret '):
            return ('ret',)
        if ins == 'unreachable':
            return ('dead',)
        m = re.match(r'br label %([\w.]+)$', ins)
        if m:
            return ('br', m.group(1))
        m = re.match(r'br i1 ([^,]+), label %([\w.]+), label %([\w.]+)$', ins)
        if m:
            return ('cbr', self.val(m.group(1), 'i1', env), m.group(2), m.group(3))
        m = re.match(r'switch (\S+) ([^,]+), label %([\w.]+) \[(.*)\]$', ins)
        if m:
            t = m.group(1)
            x = self.val(m.group(2), t, env)
            cases = [(self.val(v, t, env), l) for v, l in re.findall(r'\S+ (-?\d+), label %([\w.]+)', m.group(4))]
            return ('switch', x, cases, m.group(3))
        m = re.match(r'store (?:atomic )?(?:volatile )?%s ([^,]+), ptr ([^,]+)' % TY, ins)
        if m:
            t = m.group(1)
            v = self.vecbv(m.group(2), t, env) if t.startswith('<') else self.val(m.group(2), t, env)
            self.store(regions, self.ptr(m.group(3), env), t, v)
            return None
        m = re.match(r'(?:tail )?call void @llvm\.x86\.sse\.(ldmxcsr|stmxcsr)\(ptr (?:nonnull )?(\S+)\)$', ins)
        if m:
            p = self.ptr(m.group(2), env)
            if m.group(1) == 'ldmxcsr':
                regions['mxcsr'] = self.load(regions, p, 'i32')
            else:
                self.store(regions, p, 'i32', regions['mxcsr'])
            return None
        if re.match(r'(?:tail )?call void @llvm\.(assume|lifetime\.(start|end))', ins):
            return None
        m = re.match(r'(%[\w.]+) = (.*)$', ins)
        if not m:
            raise Unsupported(ins[:60])
        dst, rhs = m.group(1), m.group(2)
        env[dst] = self.expr(rhs, env, regions, prev)
        return None

    # vectors: a bit vector of the lanes, lane 0 lowest; lane-wise ops reuse the scalar ones ----------------------
    def lanes(self, x, n, et):
        w = bits_of(et)
        out = [z3.Extract(w * i + w - 1, w * i, x) for i in range(n)]
        return [z3.fpBVToFP(e, FP[et]) for e in out] if et in FP else out

    def pack(self, vals, et):
        bvs = [z3.fpToIEEEBV(v) if et in FP else self.bv(v) for v in vals]
        return z3.Concat(*reversed(bvs)) if len(bvs) > 1 else bvs[0]

    def vexpr(self, rhs, env, regions, prev):
        """Lane-wise forms of the scalar instructions on <N x T> operands, or None."""
        m = re.match(r'(\w+(?: \w+)?) <(\d+) x (\w+)> ([^,]+), (.+)$', rhs)
        if m and m.group(1).split()[0] in ('add', 'sub', 'mul', 'and', 'or', 'xor', 'shl', 'lshr', 'ashr', 'fadd', 'fsub',
                                          'fmul', 'fdiv', 'icmp', 'fcmp'):
            op, n, et = m.group(1), int(m.group(2)), m.group(3)
            t = '<%d x %s>' % (n, et)
            a = self.lanes(self.vecbv(m.group(4), t, env), n, et)
            b = self.lanes(self.vecbv(m.group(5), t, env), n, et)
            res = []
            for x, y in zip(a, b):
                sub = Run.__new__(Run)
                sub.__dict__ = self.__dict__
                e = {'%a': x, '%b': y}
                res.append(sub.expr('%s %s %%a, %%b' % (op, et), e, regions, prev))
            if op.startswith(('icmp', 'fcmp')):
                return z3.Concat(*reversed([self.bv(r) for r in res])) if n > 1 else self.bv(res[0])
            return self.pack(res, et)
        m = re.match(r'fneg <(\d+) x (\w+)> (\S+)$', rhs)
        if m:
            n, et = int(m.group(1)), m.group(2)
            return self.pack([z3.fpNeg(v) for v in self.lanes(self.vecbv(m.group(3), '<%d x %s>' % (n, et), env), n, et)], et)
        m = re.match(r'(fpext|fptrunc|sitofp|uitofp|fptosi|fptoui|zext|sext|trunc) <(\d+) x (\w+)> (\S+) to <\d+ x (\w+)>$', rhs)
        if m:
            op, n, f, v, t = m.group(1), int(m.group(2)), m.group(3), m.group(4), m.group(5)
            res = []
            for x in self.lanes(self.vecbv(v, '<%d x %s>' % (n, f), env), n, f):
                sub = Run.__new__(Run)
                sub.__dict__ = self.__dict__
                res.append(sub.expr('%s %s %%a to %s' % (op, f, t), {'%a': x}, regions, prev))
            return self.pack(res, t)
        m = re.match(r'bitcast (<[^>]+>|\S+) (\S+) to (<[^>]+>|\S+)$', rhs)
        if m and (m.group(1).startswith('<') or m.group(3).startswith('<')):
            f, v, t = m.groups()
            x = self.vecbv(v, f, env) if f.startswith('<') else self.val(v, f, env)
            if not f.startswith('<') and f in FP:
                x = z3.fpToIEEEBV(x)
            if not t.startswith('<') and t in FP:
                return z3.fpBVToFP(x, FP[t])
            return x
        m = re.match(r'shufflevector <(\d+) x (\w+)> ([^,]+), <\d+ x \w+> ([^,]+), <(\d+) x i32> <(.*)>$', rhs)
        if m:
            n, et = int(m.group(1)), m.group(2)
            t = '<%d x %s>' % (n, et)
            w = bits_of(et)
            src = self.lanes(self.vecbv(m.group(3), t, env), n, 'i%d' % w) + self.lanes(self.vecbv(m.group(4), t, env), n, 'i%d' % w)
            idx = [x.strip().split()[-1] for x in m.group(6).split(',')]
            out = [src[int(i)] if i not in ('poison', 'undef') else z3.BitVecVal(0, w) for i in idx]
            return z3.Concat(*reversed(out)) if len(out) > 1 else out[0]
        m = re.match(r'shufflevector <(\d+) x (\w+)> ([^,]+), <\d+ x \w+> ([^,]+), <(\d+) x i32> zeroinitializer$', rhs)
        if m:
            n, et = int(m.group(1)), m.group(2)
            w = bits_of(et)
            l0 = self.lanes(self.vecbv(m.group(3), '<%d x %s>' % (n, et), env), n, 'i%d' % w)[0]
            return z3.Concat(*([l0] * int(m.group(5))))
        m = re.match(r'select (i1|<\d+ x i1>) ([^,]+), (<(\d+) x (\w+)>) ([^,]+), <[^>]+> (.+)$', rhs)
        if m:
            t, n, et = m.group(3), int(m.group(4)), m.group(5)
            a = self.lanes(self.vecbv(m.group(6), t, env), n, 'i%d' % bits_of(et))
            b = self.lanes(self.vecbv(m.group(7), t, env), n, 'i%d' % bits_of(et))
            if m.group(1) == 'i1':
                c = self.val(m.group(2), 'i1', env)
                return z3.If(c, self.vecbv(m.group(6), t, env), self.vecbv(m.group(7), t, env))
            cs = self.lanes(self.vecbv(m.group(2), '<%d x i1>' % n, env), n, 'i1')
            out = [z3.If(c == 1, x, y) for c, x, y in zip(cs, a, b)]
            return z3.Concat(*reversed(out)) if n > 1 else out[0]
        return None

    def expr(self, rhs, env, regions, prev):
        rhs = re.sub(r' range\([^)]*\)', '', rhs)
        rhs = re.sub(r'\b(nneg|nuw|nsw|exact|disjoint|inbounds|samesign|nnan|ninf|nsz|arcp|contract|afn|reassoc|fast|noundef|nonnull) ', '', rhs)
        if '<' in rhs and not rhs.startswith(('load', 'alloca', 'getelementptr', 'phi')):
            v = self.vexpr(rhs, env, regions, prev)
            if v is not None:
                return v
        m = re.match(r'alloca (\S+)', rhs)
        if m:
            Run.allocas += 1
            name = 'alloca%d' % Run.allocas
            regions[name] = z3.Array(name, z3.BitVecSort(64), z3.BitVecSort(8))  # uninitialised: anything
            return ('ptr', name, z3.BitVecVal(0, 64))
        m = re.match(r'freeze (\S+) (\S+)$', rhs)
        if m:
            return self.val(m.group(2), m.group(1), env)
        m = re.match(r'(fptosi|fptoui) (float|double) (\S+) to (i\d+)$', rhs)
        if m:
            x = self.val(m.group(3), m.group(2), env)
            f = z3.fpToSBV if m.group(1) == 'fptosi' else z3.fpToUBV
            return f(z3.RTZ(), x, z3.BitVecSort(bits_of(m.group(4))))
        m = re.match(r'extractelement <(\d+) x (\w+)> ([^,]+), i\d+ (\d+)$', rhs)
        if m:
            n, et = int(m.group(1)), m.group(2)
            w = bits_of(et)
            x = self.vecbv(m.group(3), '<%d x %s>' % (n, et), env)
            i = int(m.group(4))
            r = z3.Extract(w * i + w - 1, w * i, x)
            return z3.fpBVToFP(r, FP[et]) if et in FP else r
        m = re.match(r'insertelement <(\d+) x (\w+)> ([^,]+), \w+ ([^,]+), i\d+ (\d+)$', rhs)
        if m:
            n, et = int(m.group(1)), m.group(2)
            w = bits_of(et)
            t = '<%d x %s>' % (n, et)
            x = self.vecbv(m.group(3), t, env)
            e = self.val(m.group(4), et, env)
            e = z3.fpToIEEEBV(e) if et in FP else self.bv(e)
            i = int(m.group(5))
            parts = [z3.Extract(w * k + w - 1, w * k, x) if k != i else e for k in range(n)]
            return z3.Concat(*reversed(parts)) if n > 1 else parts[0]
        m = re.match(r'load (?:atomic )?(?:volatile )?%s, ptr ([^,]+)' % TY, rhs)
        if m:
            return self.load(regions, self.ptr(m.group(2), env), m.group(1))
        m = re.match(r'getelementptr i8, ptr ([^,]+), i(\d+) (\S+)$', rhs)
        if m:
            p = self.ptr(m.group(1), env)
            k = self.val(m.group(3), 'i' + m.group(2), env)
            k = z3.SignExt(64 - k.size(), k) if k.size() < 64 else k
            return ('ptr', p[1], z3.simplify(p[2] + k))
        m = re.match(r'(add|sub|mul|and|or|xor|shl|lshr|ashr|udiv|sdiv|urem|srem) (\S+) ([^,]+), (.+)$', rhs)
        if m:
            op, t = m.group(1), m.group(2)
            a, b = self.val(m.group(3), t, env), self.val(m.group(4), t, env)
            if t == 'i1':
                return {'and': z3.And, 'or': z3.Or, 'xor': z3.Xor}[op](a, b)
            return {'add': lambda: a + b, 'sub': lambda: a - b, 'mul': lambda: a * b, 'and': lambda: a & b,
                    'or': lambda: a | b, 'xor': lambda: a ^ b, 'shl': lambda: a << b, 'lshr': lambda: z3.LShR(a, b),
                    'ashr': lambda: a >> b, 'udiv': lambda: z3.UDiv(a, b), 'sdiv': lambda: a / b,
                    'urem': lambda: z3.URem(a, b), 'srem': lambda: z3.SRem(a, b)}[op]()
        m = re.match(r'(fadd|fsub|fmul|fdiv) (float|double) ([^,]+), (.+)$', rhs)
        if m:
            t = m.group(2)
            a, b = self.daz(self.val(m.group(3), t, env), regions), self.daz(self.val(m.group(4), t, env), regions)
            return self.ftz({'fadd': z3.fpAdd, 'fsub': z3.fpSub, 'fmul': z3.fpMul, 'fdiv': z3.fpDiv}[m.group(1)](RNE, a, b), regions)
        m = re.match(r'fneg (float|double) (\S+)$', rhs)
        if m:
            return z3.fpNeg(self.val(m.group(2), m.group(1), env))
        m = re.match(r'icmp (\w+) (\S+) ([^,]+), (.+)$', rhs)
        if m:
            t = m.group(2)
            if t == 'ptr':
                raise Unsupported('pointer compare')
            a, b = self.val(m.group(3), t, env), self.val(m.group(4), t, env)
            if t == 'i1':
                a, b = self.bv(a), self.bv(b)
            return {'eq': lambda: a == b, 'ne': lambda: a != b, 'ult': lambda: z3.ULT(a, b), 'ule': lambda: z3.ULE(a, b),
                    'ugt': lambda: z3.UGT(a, b), 'uge': lambda: z3.UGE(a, b), 'slt': lambda: a < b, 'sle': lambda: a <= b,
                    'sgt': lambda: a > b, 'sge': lambda: a >= b}[m.group(1)]()
        m = re.match(r'fcmp (\w+) (float|double) ([^,]+), (.+)$', rhs)
        if m:
            t = m.group(2)
            a, b = self.daz(self.val(m.group(3), t, env), regions), self.daz(self.val(m.group(4), t, env), regions)
            uno = z3.Or(z3.fpIsNaN(a), z3.fpIsNaN(b))
            base = {'eq': z3.fpEQ, 'ne': lambda x, y: z3.Not(z3.fpEQ(x, y)), 'lt': z3.fpLT, 'le': z3.fpLEQ,
                    'gt': z3.fpGT, 'ge': z3.fpGEQ}
            p = m.group(1)
            if p in ('true', 'false'):
                return z3.BoolVal(p == 'true')
            if p == 'ord':
                return z3.Not(uno)
            if p == 'uno':
                return uno
            c = base[p[1:]](a, b)
            return z3.And(z3.Not(uno), c) if p[0] == 'o' else z3.Or(uno, c)
        m = re.match(r'select i1 ([^,]+), (\S+) ([^,]+), \S+ (.+)$', rhs)
        if m:
            t = m.group(2)
            if t == 'ptr':
                raise Unsupported('pointer select')
            return z3.If(self.val(m.group(1), 'i1', env), self.val(m.group(3), t, env), self.val(m.group(4), t, env))
        m = re.match(r'(zext|sext|trunc) (\S+) (\S+) to (\S+)$', rhs)
        if m:
            op, f, v, t = m.groups()
            x = self.bv(self.val(v, f, env))
            nf, nt = bits_of(f), bits_of(t)
            if op == 'trunc':
                r = z3.Extract(nt - 1, 0, x)
                return r == 1 if t == 'i1' else r
            return (z3.ZeroExt if op == 'zext' else z3.SignExt)(nt - nf, x)
        m = re.match(r'bitcast (\S+) (\S+) to (\S+)$', rhs)
        if m:
            f, v, t = m.groups()
            x = self.val(v, f, env)
            if f in FP and t not in FP:
                return z3.fpToIEEEBV(x)
            if t in FP and f not in FP:
                return z3.fpBVToFP(x, FP[t])
            return x
        m = re.match(r'(fpext|fptrunc) (float|double) (\S+) to (float|double)$', rhs)
        if m:
            return self.ftz(z3.fpFPToFP(RNE, self.daz(self.val(m.group(3), m.group(2), env), regions), FP[m.group(4)]), regions)
        m = re.match(r'(sitofp|uitofp) (\S+) (\S+) to (float|double)$', rhs)
        if m:
            x = self.val(m.group(3), m.group(2), env)
            return (z3.fpSignedToFP if m.group(1) == 'sitofp' else z3.fpUnsignedToFP)(RNE, x, FP[m.group(4)])
        m = re.match(r'phi %s (.+)$' % TY, rhs)
        if m:
            for vtok, lab in re.findall(r'\[ ([^,\[]+), %([\w.]+) \]', m.group(2)):
                if lab == prev:
                    t = m.group(1)
                    return self.vecbv(vtok, t, env) if t.startswith('<') else self.val(vtok, t, env)
            raise Unsupported('phi without the predecessor')
        m = re.match(r'(?:tail )?call (?:fast )?%s @(llvm\.[\w.]+)\((.*)\)' % TY, rhs)
        if m:
            t, fn = m.group(1), m.group(2)
            args = [a.strip() for a in re.split(r',(?![^(]*\))', m.group(3))]
            vals = []
            for a in args:
                am = re.match(r'%s(?: (?:noundef|nonnull|signext|zeroext|immarg))* (\S+)$' % TY, a)
                if not am:
                    raise Unsupported('call argument ' + a[:40])
                at = am.group(1)
                vals.append(self.vecbv(am.group(2), at, env) if at.startswith('<') else self.val(am.group(2), at, env))
            base = fn.split('.')[1]
            if base == 'bswap':
                x = vals[0]
                lanes = re.match(r'<(\d+) x i(\d+)>', t)
                lane_n, w = (int(lanes.group(1)), int(lanes.group(2))) if lanes else (1, x.size())
                out = []
                for l in range(lane_n):
                    e = z3.Extract(w * l + w - 1, w * l, x)
                    out.append(z3.Concat(*[z3.Extract(8 * i + 7, 8 * i, e) for i in range(w // 8)]) if w > 8 else e)
                return z3.Concat(*reversed(out)) if lane_n > 1 else out[0]
            if base in ('fma', 'fmuladd'):
                return self.ftz(z3.fpFMA(RNE, *[self.daz(v, regions) for v in vals]), regions)
            if base in ('ctlz', 'cttz'):
                x = vals[0]
                n = x.size()
                r = z3.BitVecVal(n, n)
                order = range(n) if base == 'ctlz' else reversed(range(n))
                for i in order:  # the lowest set bit for ctlz wins last: build from the far end
                    bit = i if base == 'ctlz' else i
                    r = z3.If(z3.Extract(bit, bit, x) == 1, z3.BitVecVal(n - 1 - bit if base == 'ctlz' else bit, n), r)
                return r
            if base == 'fabs':
                return z3.fpAbs(vals[0])
            if base == 'sqrt':
                return self.ftz(z3.fpSqrt(RNE, self.daz(vals[0], regions)), regions)
            if base in ('smin', 'smax', 'umin', 'umax'):
                a, b = vals
                c = {'smin': a < b, 'smax': a > b, 'umin': z3.ULT(a, b), 'umax': z3.UGT(a, b)}[base]
                return z3.If(c, a, b)
            if base == 'copysign':
                return z3.If(z3.fpIsNegative(vals[1]) , z3.fpNeg(z3.fpAbs(vals[0])), z3.fpAbs(vals[0]))
            if base in ('fshl', 'fshr'):
                a, b, s = vals
                n = a.size()
                s = z3.URem(s, n)
                wide = z3.Concat(a, b)
                if base == 'fshl':
                    return z3.Extract(2 * n - 1, n, wide << z3.ZeroExt(n, s))
                return z3.Extract(n - 1, 0, z3.LShR(wide, z3.ZeroExt(n, s)))
            raise Unsupported('intrinsic ' + fn)
        raise Unsupported(rhs[:70])


def final(results, region):
    """The region after the call, as one array: the paths' arrays chosen by their conditions."""
    arr = results[-1][2 if region == 'mem' else 1]
    for cond, ctx, mem in reversed(results[:-1]):
        arr = z3.If(cond, mem if region == 'mem' else ctx, arr)
    return arr


OUT_OFFS = [0, 32, 40, 48, 56, 64, 72, 80] + [CTX_F1 + 8 * i for i in range(13)]  # r3, r4-r10, f1-f13


def prove(lifted, original, ret, outs, timeout_ms=60000):
    ctx = z3.Array('ctx', z3.BitVecSort(64), z3.BitVecSort(8))
    mem = z3.Array('mem', z3.BitVecSort(64), z3.BitVecSort(8))
    rl = Run(lifted[1], lifted[2], ctx, mem).go()
    ro = Run(original[1], original[2], ctx, mem).go()
    ml, mo = final(rl, 'mem'), final(ro, 'mem')
    cl, co = final(rl, 'ctx'), final(ro, 'ctx')
    sp = z3.Concat(*[z3.Select(ctx, z3.BitVecVal(CTX_R1 + i, 64)) for i in reversed(range(4))])
    a = z3.BitVec('a', 32)
    dead = z3.And(z3.ULT(a, sp + 0x60), z3.UGE(a, sp - 0x10000))
    a64 = z3.ZeroExt(32, a)
    diffs = [z3.And(z3.Not(dead), z3.Select(ml, a64) != z3.Select(mo, a64))]
    regs = []
    if ret == 'Int':
        regs += [CTX_R3 + i for i in range(4)]  # the low word: the checker compares r3.u32
    if ret == 'Float':
        regs += [CTX_F1 + i for i in range(8)]
    for i, o in enumerate(OUT_OFFS):
        if outs >> i & 1:
            regs += [o + k for k in range(8)]
    for o in regs:
        diffs.append(z3.Select(cl, z3.BitVecVal(o, 64)) != z3.Select(co, z3.BitVecVal(o, 64)))
    s = z3.Solver()
    s.set('timeout', timeout_ms)
    s.add(z3.Or(*diffs))
    r = s.check()
    if r == z3.unsat:
        return 'proved', ''
    if r == z3.sat:
        mdl = s.model()
        which = 'memory at %s' % mdl.eval(a) if z3.is_true(mdl.eval(diffs[0], model_completion=True)) else 'a return register'
        return 'differs', which
    return 'unknown', s.reason_unknown()


def main(argv):
    lift_ll, recomp_ll, src, addrs = argv[1], argv[2], argv[3], argv[4:]
    kinds = {m.group(1): (m.group(2), int(m.group(3), 16)) for m in re.finditer(
        r'LiftStats s\(0x([0-9A-F]{8}), LiftReturn::(\w+), \d+, 0x([0-9A-F]+)\)', open(src).read())}
    parse_globals(recomp_ll)
    L = parse_functions(lift_ll, ['lifted_' + a for a in addrs])
    O = parse_functions(recomp_ll, ['__imp__sub_' + a for a in addrs])
    for a in addrs:
        l = [f for f in L.get('lifted_' + a, []) if f[0].startswith('?lifted_' + a + '@')]
        o = [f for f in O.get('__imp__sub_' + a, []) if f[0] == '__imp__sub_' + a]
        if not l or not o:
            print(a, 'missing', 'lifted' if not l else 'original')
            continue
        try:
            ret, outs = kinds[a]
            status, why = prove(l[0], o[0], ret, outs)
        except Unsupported as e:
            status, why = 'unsupported', str(e)
        except KeyError as e:
            status, why = 'unsupported', 'value %s' % e
        print(a, status, why)
        sys.stdout.flush()


if __name__ == '__main__':
    main(sys.argv)
