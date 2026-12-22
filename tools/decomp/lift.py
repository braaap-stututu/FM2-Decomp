"""Lifts game functions from Ghidra's decompiled C into C++ that builds into the port (out/lift, never committed).

  py -3 tools/decomp/lift.py <info.jsonl> [--keep out/lift_check.tsv[,more.tsv]] [--strict] [--out out/lift]

info.jsonl comes from ghidra/LiftInfoFm2.java (the C plus each parameter's register and each global's type).
Each function's C is parsed (pycparser) and written out against guest memory: loads and stores go through
lift::Load/Store (big-endian, 32-bit addresses), parameters come from and results go to the registers Ghidra
says, and calls go to the other functions through the register context, recompiled or lifted. Anything the lifter
doesn't understand rejects the function, which then stays recompiled: the reasons are counted in
out/lift/report.tsv.

Without --keep every lifted function goes in, to be checked: build with -DFM2_STORE_LOG=ON and run with
FM2_DECOMP_CHECK=1, which writes out/lift_check.tsv. With --keep, only functions that ran in the check and never
differed are written.
"""
import collections
import json
import os
import re
import struct
import sys

from pycparser import c_ast, c_parser
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ppcdir import ppc_tu4  # noqa: E402

ROOT = os.environ.get('LIFT_ROOT') or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # (a round's snapshot of lift.py runs from elsewhere)
IMAGE_BASE = 0x82000000


class Reject(Exception):
    pass


# ---- types ---------------------------------------------------------------------------------------------------

class T:
    """kind: int (size, signed), bool, float (size), ptr (to), func, void, array (to, n), opaque (name, size)"""

    def __init__(self, kind, size=0, signed=False, to=None, n=0, name='', raw=False):
        self.kind, self.size, self.signed, self.to, self.n, self.name = kind, size, signed, to, n, name
        self.raw = raw  # Ghidra's undefinedN: bits of no known type, so casts to and from float reinterpret

    def cpp(self):
        if self.kind == 'int':
            return '%sint%d_t' % ('' if self.signed else 'u', self.size * 8)
        if self.kind == 'bool':
            return 'bool'
        if self.kind == 'float':
            return 'float' if self.size == 4 else 'double'
        if self.kind in ('ptr', 'array'):
            return 'uint32_t'
        if self.kind == 'vec':
            return 'lift::V128'
        raise Reject('type ' + self.kind)

    def bytes(self):
        if self.kind in ('int', 'float', 'opaque'):
            if not self.size:
                raise Reject('size of ' + (self.name or self.kind))
            return self.size
        if self.kind == 'bool':
            return 1
        if self.kind == 'ptr':
            return 4
        if self.kind == 'vec':
            return 16
        if self.kind == 'array':
            return self.to.bytes() * self.n
        raise Reject('size of ' + self.kind)

    def scalar(self):
        return self.kind in ('int', 'bool', 'float', 'ptr')


INT = {
    'undefined': (1, False), 'undefined1': (1, False), 'undefined2': (2, False), 'undefined4': (4, False),
    'undefined8': (8, False), 'byte': (1, False), 'uchar': (1, False), 'char': (1, True), 'sbyte': (1, True),
    'ushort': (2, False), 'short': (2, True), 'word': (2, False), 'uint': (4, False), 'int': (4, True),
    'dword': (4, False), 'longlong': (8, True), 'ulonglong': (8, False), 'qword': (8, False),
    'wchar16': (2, False), 'wchar_t': (2, False),
}
U64 = T('int', 8, False)
VEC = T('vec', 16)  # a VMX register's 128 bits (lift_vmx.h's lift::V128)


def is_vec16(t):
    """Ghidra's undefined1[16]: a vector register's value (in a cast, or a local held in v/vs registers)"""
    return t.kind == 'vec' or (t.kind == 'array' and t.n == 16 and t.to.kind == 'int' and t.to.size == 1)
I32 = T('int', 4, True)
U32 = T('int', 4, False)



def tu_build_dirs(sub):
    """<sub> in every build folder that has it (TU builds: remapped/ and generated/ are their address-translated
    sources), not only the PC's build/cov and build/tu: the Deck's are build/deck-tu*, for example."""
    b = os.path.join(ROOT, 'build')
    return sorted(os.path.join('build', d, sub) for d in (os.listdir(b) if os.path.isdir(b) else [])
                  if os.path.isdir(os.path.join(b, d, sub)))

def named_type(names):
    n = ' '.join(names)
    if n in INT:
        return T('int', *INT[n], raw=n.startswith('undefined'))
    if n == 'bool':
        return T('bool')
    if n == 'float':
        return T('float', 4)
    if n == 'double':
        return T('float', 8)
    if n == 'void':
        return T('void')
    if n == 'code':
        return T('func')
    if n == 'vec128':  # ApplyVecRetFm2's typedef for a vector result (undefined1[16] in v1, 20 Dec)
        return VEC
    return T('opaque', name=n)


def type_of(node):
    if isinstance(node, c_ast.TypeDecl):
        return named_type(node.type.names)
    if isinstance(node, c_ast.PtrDecl):
        to = type_of(node.type)
        return T('ptr', to=VEC if is_vec16(to) else to)  # (undefined1 (*) [16])p: a vector in guest memory
    if isinstance(node, c_ast.ArrayDecl):
        return T('array', to=type_of(node.type), n=int(node.dim.value, 0))
    if isinstance(node, c_ast.Typename):
        return type_of(node.type)
    if isinstance(node, c_ast.FuncDecl):
        return T('func')
    raise Reject('declarator ' + type(node).__name__)


def promote(a, b):
    """C's usual arithmetic conversions, for the result type of a binary operator"""
    if a.kind == 'float' or b.kind == 'float':
        return T('float', max(a.size if a.kind == 'float' else 0, b.size if b.kind == 'float' else 0))

    def rank(t):
        if t.kind == 'bool':
            return T('int', 4, True)
        if t.kind == 'int' and t.size < 4:
            return T('int', 4, True)
        return t
    a, b = rank(a), rank(b)
    if a.size != b.size:
        return a if a.size > b.size else b
    return a if not a.signed else b


def parse_type(name):
    """a type from its Ghidra display name ("int *", "float"), or None"""
    name = name.strip()
    stars = name.count('*')
    t = named_type(name.replace('*', '').split())
    if t.kind == 'opaque' and not stars:
        return None
    for _ in range(stars):
        t = T('ptr', to=t)
    return t


def reg_read(cls, num, t):
    """a register's value as type t: converted where the register holds that kind of value, else bit for bit"""
    if cls == 'r':
        if t.kind == 'float':
            return 'std::bit_cast<%s>(ctx.r%d.u%d)' % (t.cpp(), num, t.size * 8)
        if t.kind == 'bool':  # a byte: the rest of the register is whatever was there
            return 'bool(ctx.r%d.u8)' % num
        return '%s(ctx.r%d.u64)' % (t.cpp(), num)
    if t.kind == 'float':
        return '%s(ctx.f%d.f64)' % (t.cpp(), num)
    if t.kind == 'int' and t.size == 8:
        return '%s(ctx.f%d.u64)' % (t.cpp(), num)
    if t.kind == 'int' and t.size == 4:
        return '%s(std::bit_cast<uint32_t>(float(ctx.f%d.f64)))' % (t.cpp(), num)
    raise Reject('float register as ' + t.kind)


def reg_write(cls, num, t, code):
    if t.kind == 'vec':
        raise Reject('vector argument')  # (vector registers are passed by no lifted call)
    if cls == 'r':
        if t.kind == 'float':
            return 'ctx.r%d.u64 = std::bit_cast<uint%d_t>(%s(%s));' % (num, t.size * 8, t.cpp(), code)
        ext = 'int64_t' if t.kind == 'int' and t.signed else 'uint64_t'
        return 'ctx.r%d.u64 = uint64_t(%s(%s));' % (num, ext, code)
    if t.kind == 'float':
        return 'ctx.f%d.f64 = double(%s);' % (num, code)
    if t.kind == 'int' and t.size == 8:
        return 'ctx.f%d.u64 = uint64_t(%s);' % (num, code)
    if t.kind == 'int' and t.size == 4:
        return 'ctx.f%d.f64 = double(std::bit_cast<float>(uint32_t(%s)));' % (num, code)
    raise Reject('float register from ' + t.kind)


CTR_FROM = re.compile(r'^\s*(?:ctx\.)?ctr\.u64 = ctx\.r(\d+)\.u64;')
LOADED_VIA = re.compile(r'^\s*ctx\.r(\d+)\.u64 = PPC_LOAD_U32\(ctx\.r(\d+)\.u32 \+ -?\d+\);')
REG_READ = re.compile(r'ctx\.([rf])(\d+)\.')
ARG_WRITE = re.compile(r'^\s*ctx\.([rf])(\d+)\.\w+\s*=[^=]')
V_WRITE = re.compile(r'^\s*(?:simde_mm_store_(?:ps|si128)\(\(?(?:simde__m128i\*\))?ctx\.v(\d+)\.\w+,|ctx\.v(\d+)\s*=[^=])')
ARG_CALL = re.compile(r'\bsub_([0-9A-F]{8})\(ctx, base\)|PPC_CALL_INDIRECT_FUNC|\b(__imp__(?!sub_)\w+)\(ctx, base\)')
# Kernel imports a check's lifted run can follow (src/kernel/imports_rtl.cpp runs them against the overlay): lifted
# code may call these. Any other import ends the lifted run, so a function calling one could never be judged.
# imports lifted code may call: inside a check they work on the overlay (src/kernel/imports_rtl.cpp: the critical
# sections, their initialisation too since 3 Dec: 70 functions only initialise one, 50 of them with a spin count, which
# the port ignores). Each reads only r3 (the section).
FOLLOWED_IMPORTS = {'__imp__RtlEnterCriticalSection', '__imp__RtlLeaveCriticalSection', '__imp__RtlInitializeCriticalSection',
                    '__imp__RtlInitializeCriticalSectionAndSpinCount'}


def arg_names(kind, n):
    return '%s%d' % (kind, n) if (kind == 'r' and 3 <= n <= 10) or (kind == 'f' and 1 <= n <= 13) else None


STACK_STORE = re.compile(r'PPC_STORE_U(?:8|16|32|64)\(ctx\.r1\.u32 \+ (\d+),')
STACK_ARGS = 0x50  # the first stack argument (the ninth integer one): stw r11,84(r1) before 82774DA0's call


def stack_pairs(body):
    """{(call target, argument register): {r1 offsets}} for the argument registers the original loads whole (ld) from its
    own frame before a call: a structure passed by value, two floats a register"""
    out, last = {}, {}
    for line in body.split('\n'):
        w = ARG_WRITE.match(line)
        if w and w.group(1) == 'r':
            m = re.search(r'PPC_LOAD_U64\(ctx\.r1\.u32 \+ (\d+)\)', line)
            last['r' + w.group(2)] = int(m.group(1)) if m else None
        c = ARG_CALL.search(line)
        if c:
            target = int(c.group(1), 16) if c.group(1) else c.group(2) or 'indirect'
            for r, n in last.items():
                if n is not None:
                    out.setdefault((target, r), set()).add(n)
            last = {}
    return out


def call_setup(body):
    """{call target (an address, or 'indirect'): the argument registers the original writes before calling it, and
    'sN' for each stack argument slot it stores to (the lifter passes none)}"""
    # A slot at r1+0x50 or above that the function stores to right before a call but never loads, and whose address
    # it never takes (addi rX,r1,N: a local the callee is handed), can only be read by the callee: a stack argument.
    # Ghidra's C drops those (82774DA0 passes a ninth flag; lifted, the callee read whatever was there and the race
    # took 13 s longer to load).
    loaded = {int(n) for n in re.findall(r'PPC_LOAD_U\d+\(ctx\.r1\.u32 \+ (\d+)\)', body)}
    based = [int(n) for n in re.findall(r'ctx\.r(?!1\.)\d+\.s64 = ctx\.r1\.s64 \+ (\d+);', body)]
    out = {}
    stack = set()
    written = {}  # argument register -> the line that last wrote it, since the last call
    last = {}  # the same for every register
    ctr = None
    used = set()  # argument registers read by an instruction since they were last written
    for line in body.split('\n'):
        w = ARG_WRITE.match(line)
        rhs = line[w.end() - 1:] if w else line
        for k, n in REG_READ.findall(rhs):
            r = arg_names(k, int(n))
            if r and r in written:
                used.add(r)
        if w:
            r = arg_names(w.group(1), int(w.group(2)))
            if r:
                written[r] = line
                used.discard(r)
            last[w.group(1) + w.group(2)] = line
        vw = V_WRITE.match(line)
        if vw:
            # a vector register the original sets up before a call (the lifter passes none: a callee that reads it,
            # livein.py --vectors, makes the call "drop an argument")
            written['v' + (vw.group(1) or vw.group(2))] = line
        st = STACK_STORE.search(line)
        if st:
            n = int(st.group(1))
            if n >= STACK_ARGS and n not in loaded and not any(b <= n for b in based):
                stack.add('s%d' % n)
        c = CTR_FROM.match(line)
        if c:
            ctr = 'r' + c.group(1)
        m = ARG_CALL.search(line)
        if m:
            target = int(m.group(1), 16) if m.group(1) else m.group(2) or 'indirect'
            regs = set(written)
            if target == 'indirect' and ctr:
                # Not arguments: the register the target was loaded into (lwz r10,56(r11); mtctr r10), and the ones
                # before it in that chain of loads that were loaded themselves (the vtable pointer). The chain's
                # root, the object, is an argument like any other. Only while each still holds the chain's value.
                r = ctr
                for _ in range(3):
                    ld = LOADED_VIA.match(last.get(r, ''))
                    if not ld or ld.group(1) != r[1:]:
                        break
                    regs.discard(r)
                    r = 'r' + ld.group(2)
            if target == 'indirect':
                # The compiler can't know a call through a pointer's callee, so it passes the declared arguments by
                # the ABI: r3, r4, ... and f1, f2, ... without gaps. A register written for another instruction's use
                # (li r10,0; stw r10,48(r31)) past a gap isn't one of them (218 functions were rejected over r10).
                for k, first in (('r', 3), ('f', 1)):
                    for r in sorted((x for x in regs if x[0] == k), key=lambda x: int(x[1:])):
                        n = int(r[1:])
                        if r in used and any('%s%d' % (k, i) not in regs for i in range(first, n)):
                            regs.discard(r)
                # vectors likewise go in v1, v2, ...: v0 or a v13 alone is scratch (21 Dec: 826635B8, the tyre heat
                # model, rejected over v0 and v13)
                if VEC_GAPS:
                    run = 1
                    while 'v%d' % run in regs:
                        run += 1
                    regs = {r for r in regs if r[0] != 'v' or 1 <= int(r[1:]) < run}
            out.setdefault(target, set()).update(regs | stack)
            written, last, stack, used = {}, {}, set(), set()
            ctr = None
    return out


# ---- VMX: Ghidra's vector helpers -> lift_vmx.h (each the instruction as XenonRecomp emits it) ------------------
# name: (helper, vector operands, immediate operands, float: takes ctx and sets the flush mode)
VMX = {}
for _names, _h, _nv, _ni, _f in (
        (('vmulfp128', 'vectorMultiplyFloatingPoint'), 'Mul', 2, 0, True),
        (('vaddfp128', 'vectorAddFloatingPoint'), 'Add', 2, 0, True),
        (('vsubfp128', 'vectorSubtractFloatingPoint'), 'Sub', 2, 0, True),
        (('vmaddfp128', 'vmaddcfp128', 'vectorMultiplyAddFloatingPoint'), 'MAdd', 3, 0, True),
        (('vnmsubfp128', 'vectorNegativeMultiplySubtractFloatingPoint'), 'NMSub', 3, 0, True),
        (('vmsum3fp128',), 'Dot3', 2, 0, True),
        (('vmsum4fp128',), 'Dot4', 2, 0, True),
        (('vrsqrtefp128', 'vectorReciprocalSquareRootEstimateFloatingPoint'), 'RSqrtE', 1, 0, True),
        (('vrefp128', 'vectorReciprocalEstimateFloatingPoint'), 'RecipE', 1, 0, True),
        (('vcmpeqfp128', 'vectorCompareEqualToFloatingPoint'), 'CmpEq', 2, 0, True),
        (('vcmpgtfp128', 'vectorCompareGreaterThanFloatingPoint'), 'CmpGt', 2, 0, True),
        (('vcmpgefp128', 'vectorCompareGreaterThanOrEqualToFloatingPoint'), 'CmpGe', 2, 0, True),
        (('vminfp128', 'vectorMinimumFloatingPoint'), 'Min', 2, 0, True),
        (('vmaxfp128', 'vectorMaximumFloatingPoint'), 'Max', 2, 0, True),
        (('vcsxwfp128', 'vectorConvertFromSignedFixedPointWord'), 'CvtS', 1, 1, True),
        (('vcuxwfp128', 'vectorConvertFromUnsignedFixedPointWord'), 'CvtU', 1, 1, True),
        (('vsel128', 'vectorConditionalSelect'), 'Sel', 3, 0, False),
        (('vrlimi128',), 'Rlimi', 2, 2, False),
        (('vpermwi128',), 'Permwi', 1, 1, False),
        (('vspltw128', 'vectorSplatWord'), 'Spltw', 1, 1, False),
        (('vspltisw128', 'vectorSplatImmediateSignedWord'), 'Spltisw', 0, 1, False),
        (('vectorSplatImmediateSignedByte',), 'Spltisb', 0, 1, False),
        (('vmrghw128', 'vectorMergeHighWord'), 'MrgH', 2, 0, False),
        (('vmrglw128', 'vectorMergeLowWord'), 'MrgL', 2, 0, False),
        (('vslw128', 'vectorShiftLeftIntegerWord'), 'Slw', 2, 0, False),
        (('vperm128', 'vectorPermute'), 'Perm', 3, 0, False),
        (('vsldoi128', 'vectorShiftLeftDoubleByOctetImmediate'), 'Sldoi', 2, 1, False),
        (('vupkd3d128',), 'Upkd3d', 1, 1, False)):
    for _n in _names:
        VMX[_n] = (_h, _nv, _ni, _f)
VMX_BITS = {'vor128': '|', 'vxor128': '^', 'vand128': '&'}
VMX_LOADS = {'lvlx': 'Lvlx', 'lvlx128': 'Lvlx', 'lvrx': 'Lvrx', 'lvrx128': 'Lvrx'}
VMX_STORES = {'stvlx': 'Stvlx', 'stvlx128': 'Stvlx', 'stvrx': 'Stvrx', 'stvrx128': 'Stvrx'}
SCALAR_FLOAT = re.compile(r'\b(?:float|double)\b|__builtin_sqrt|__builtin_fabs')


# ---- float sums of products in the instructions' order ---------------------------------------------------------
INSN = re.compile(r'^\s*// (\w+)\.? ?(.*)$')


def results_after_calls(body):
    """{'r3', 'f1'}: which result registers the instructions after some call (bl/bctrl) read before writing them
    (up to the next branch or 12 instructions)"""
    ins = re.findall(r'^\t// (.*)$', body, re.M)
    seen = set()
    for i, x in enumerate(ins):
        if not re.match(r'(?:bl|bctrl)\b', x):
            continue
        for reg in ('r3', 'f1'):
            for y in ins[i + 1:i + 13]:
                parts = y.split(None, 1)
                if re.match(r'b', parts[0]) or len(parts) < 2:
                    break
                args = [v.strip() for v in re.split(r'[,()]', parts[1]) if v.strip()]
                if reg in args[1:] or (parts[0].startswith('st') and args and args[0] == reg):
                    seen.add(reg)
                    break
                if args and args[0] == reg:
                    break
    return seen


def float_chains(body):
    """[[product, ...]] for each fmuls-then-fmadds chain in a recompiled body, in evaluation order; a product is a
    frozenset of its two loads (base register, offset), the base register unchanged since entry (a dot product of two
    parameters' vectors: lfs f13,4(r4) ... fmuls f0,f0,f13; fmadds f0,f13,f12,f0; fmadds f1,f11,f10,f0)"""
    freg, dirty, chains = {}, set(), []
    for line in body.split('\n'):
        m = INSN.match(line)
        if not m:
            continue
        op, ops = m.group(1), [x.strip() for x in m.group(2).split(',')]
        if op == 'lfs' and len(ops) == 2:
            lm = re.fullmatch(r'(-?\d+)\((r\d+)\)', ops[1])
            freg[ops[0]] = ('load', (lm.group(2), int(lm.group(1)))) if lm and lm.group(2) not in dirty else None
            continue
        if op == 'fmuls' and len(ops) == 3:
            a, b = freg.get(ops[1]), freg.get(ops[2])
            ok = a and b and a[0] == 'load' and b[0] == 'load'
            freg[ops[0]] = ('chain', [frozenset((a[1], b[1]))]) if ok else None
            continue
        if op == 'fmadds' and len(ops) == 4:
            a, b, c = freg.get(ops[1]), freg.get(ops[2]), freg.get(ops[3])
            if a and b and c and a[0] == 'load' and b[0] == 'load' and c[0] == 'chain':
                ch = c[1] + [frozenset((a[1], b[1]))]
                freg[ops[0]] = ('chain', ch)
                chains.append(ch)
            else:
                freg[ops[0]] = None
            continue
        if ops and re.fullmatch(r'f\d+', ops[0]) and not op.startswith(('stf', 'fcmp')):
            freg[ops[0]] = None
        elif ops and re.fullmatch(r'r\d+', ops[0]) and not op.startswith(('st', 'cmp', 'b', 'tw', 'dcb', 'lfs', 'lfd')):
            dirty.add(ops[0])
    return chains


def rounded_products(body):
    """whether every fctid/fctiw(z) of a recompiled body converts the result of an fmuls (163 functions; 26 mix it with
    others and are left alone)"""
    last, srcs = {}, []
    for line in body.split('\n'):
        m = INSN.match(line)
        if not m:
            continue
        op, ops = m.group(1), [x.strip() for x in m.group(2).split(',')]
        if op.startswith('fcti'):
            srcs.append(last.get(ops[1]))
        if ops and re.fullmatch(r'f\d+', ops[0]) and not op.startswith(('stf', 'fcmp')):
            last[ops[0]] = op
    return bool(srcs) and all(x == 'fmuls' for x in srcs)


# a + b with only b a product: an fadds of an fmuls (rounded), as in a - b (21 Dec: 82575A60's fadds f11,f9,f6 after
# fmuls f6); LIFT_FUSED_LEFT_ONLY=0 treats it as a reordered fmadds, as before
FUSED_LEFT_ONLY = os.environ.get('LIFT_FUSED_LEFT_ONLY', '1') != '0'
FUSED_TREE = os.environ.get('LIFT_FUSED_TREE', '1') != '0'
# LIFT_UNREAD_VOID=<file of addresses>: only these (functions whose checks failed on the return register alone; as
# every int function it changed the check terms of 4,042, 739 of them kept)
UNREAD_VOID = (set(open(os.environ['LIFT_UNREAD_VOID']).read().upper().split()) if os.environ.get('LIFT_UNREAD_VOID')
               else set())
RAW_LIVEOUT = None  # liveout.json as read (main)
PIECE_LOAD = os.environ.get('LIFT_PIECE_LOAD', '1') != '0'  # pieces of in-memory integers read alone, raw stays raw
FOLD_CONST = os.environ.get('LIFT_FOLD_CONST', '1') != '0'  # branches on read-only constants (const_cond); 0: as printed
VEC_GAPS = os.environ.get('LIFT_VEC_GAPS', '1') != '0'  # a call through a pointer takes v1.. without gaps; 0: any vN set
CFIX = os.environ.get('LIFT_CFIX', '1') != '0'  # corrected C (cfix/); 0: Ghidra's
STACK_PAIRS = os.environ.get('LIFT_STACK_PAIRS', '1') != '0'  # structures by value in registers (stack_pairs); 0: as before
# an fsel printed as if (x < 0.0): it takes the 'less' side for a NaN too (it tests x >= 0). Only in functions with no
# float compare instruction, where every such if is an fsel (22 Dec, altered states: 8265FC00); LIFT_FSEL_NAN=0: as before
FSEL_NAN = os.environ.get('LIFT_FSEL_NAN', '1') != '0'
INT_ROUND = os.environ.get('LIFT_INT_ROUND', '1') != '0'  # the fmuls before a fctidz (rounded_products); 0: as before
SQRT_SINGLE = os.environ.get('LIFT_SQRT_SINGLE', '1') != '0'  # SQRT of a float is a float (fsqrts); 0: double, as before  # render_sums' fallback (21 Dec); 0: flat, as before
LOAD_KEY = (re.compile(r'^lift::Load<float>\(base, v_param_r(\d+)\)$'),
            re.compile(r'^lift::Load<float>\(base, uint32_t\(\(v_param_r(\d+) \+ int32_t\((0x[0-9a-f]+)u\)\)\)\)$'),
            re.compile(r'^lift::Load<float>\(base, uint32_t\(v_param_r(\d+) \+ int64_t\(int32_t\((0x[0-9a-f]+)u\)\) \* (\d+)\)\)$'))


def load_key(code):
    """(base register, offset) of a float load from a parameter, as lifted code writes it, or None"""
    for i, r in enumerate(LOAD_KEY):
        m = r.match(code)
        if m:
            off = 0 if i == 0 else int(m.group(2), 16) * (int(m.group(3)) if i == 2 else 1)
            return ('r' + m.group(1), off)
    return None


# ---- the function --------------------------------------------------------------------------------------------

REG = re.compile(r'^(r|f)(\d+):(\d+)$')
VEC_RET = re.compile(r'^(?:vs(\d+)|v(\d+)):16$')  # a vector result's storage: v1 is Ghidra's vs33


def vreg(m):
    """the VMX register number of a VEC_RET match"""
    return int(m.group(1)) - 32 if m.group(1) else int(m.group(2))
REG_INPUT = re.compile(r'^(in|extraout|unaff)_([rf])(\d+)(_\d+)?$')


class Lifter:
    def __init__(self, info, names, rets, frame, known, sigs, setup, livein, imports=None):
        self.imports = imports or {}  # thunk address -> __imp__Name, for the imports lifted code may call
        self.setup = setup
        self.livein = livein
        self.known = known
        self.sigs = sigs
        self.info = info
        self.names = names  # sanitized function name -> address
        self.rets = rets  # address -> (storage, type name, size) of the return
        self.frame = frame
        self.vars = {}  # C name -> (T, 'host' | 'guest', stack offset)
        self.globals = {}
        for g in info['globals']:
            m = re.search(r'([0-9a-fA-F]{8})', g['storage']) or re.search(r'_([0-9a-fA-F]{8})$', g['name'])
            if m:
                self.globals[sanitize(g['name'])] = (int(m.group(1), 16), g)
        self.tmp = 0
        self.nblocks = 0
        self.icall_n = 0  # indirect calls emitted so far (matched to the function's call sites in address order)
        self.calls = False
        self.addressed = set()
        self.wide = {}  # integer parameter never assigned -> its whole register as it came in
        self.extended = set()  # registers the original extends from 32 bits itself
        self.vmx = False  # vector values in it (lift_vmx.h)
        self.products = {}  # float products emitted for Lifter.fused: code -> the product in double
        self.prod_ops = {}  # product code -> its two operands' codes
        self.sums = {}  # '@SUMn@' -> [product code, ...] (a float sum of products, rendered in lift())
        self.fchains = []  # float_chains() of the recompiled function
        self.pairs = {}  # stack_pairs() of the recompiled function
        self.fselonly = False  # float comparisons are all fsels (FSEL_NAN)
        self.mulint = False  # every float-to-int conversion of the original takes an fmuls' result (rounded_products)
        self.convs = (1, 1)  # (fcfid count, fctiw/fctid count): the conversions the original makes
        self.i2f_mem = self.i2f_other = 0  # int-to-float casts of 4-byte memory reads, and the others
        self.reinterp_mem = False  # those memory reads' casts are reinterpretations
        self.f1only = False  # the original reads its calls' results from f1, never r3 (results_after_calls)

    def fresh(self):
        self.tmp += 1
        return '_t%d' % self.tmp

    # values: ('r', code, T) rvalue, ('var', name, T) host variable, ('mem', addr code, T) guest memory
    def rv(self, n):
        return self.rv_of(self.ex(n))

    def rv_of(self, v):
        """(code, T) of an evaluated value (self.ex's tuple)"""
        if v[0] == 'r':
            if v[2].kind == 'void' and not getattr(self, 'void_ok', False):
                raise Reject('value of a call without a known return')
            return v[1], v[2]
        if v[0] == 'fn':  # a function as a value: its address
            return '0x%08Xu' % v[1], T('ptr', to=T('func'))
        t = v[2]
        if t.kind == 'vec':
            if v[0] == 'var':
                return v[1], t
            if v[0] == 'mem':
                self.vmx = True
                return 'lift::LoadV(base, %s)' % v[1], t
            raise Reject('vector ' + v[0])
        if t.kind == 'array':
            if v[0] == 'mem':
                return v[1], T('ptr', to=t.to)
            raise Reject('host array')
        if t.kind == 'func':
            raise Reject('function value')
        if v[0] == 'var':
            return v[1], t
        if not t.scalar():
            raise Reject('load of ' + t.kind)
        if t.kind == 'bool':
            return 'bool(lift::Load<uint8_t>(base, %s))' % v[1], t
        return 'lift::Load<%s>(base, %s)' % (t.cpp(), v[1]), t

    def ex(self, n):
        if isinstance(n, c_ast.Constant):
            if n.type == 'string':
                raise Reject('string literal')
            if n.type in ('float', 'double'):
                return ('r', n.value, T('float', 8 if not n.value.lower().endswith('f') else 4))
            if n.type == 'char':
                return ('r', n.value, T('int', 4, True))
            v = n.value.rstrip('uUlL')
            val = int(v, 0)
            u = 'u' in n.value.lower() or (v.lower().startswith('0x') and val >= 0x80000000)
            if val >= 1 << 32 or 'll' in n.value.lower():
                t = T('int', 8, val >= 1 << 63 or 'u' in n.value.lower())
                if t.signed is False and val < 1 << 63 and not ('u' in n.value.lower()):
                    t = T('int', 8, True)
                return ('r', '%s(%sull)' % (t.cpp(), hex(val)), t)
            t = T('int', 4, not u)
            return ('r', '%s(%su)' % (t.cpp(), hex(val)), t)
        if isinstance(n, c_ast.ID):
            name = n.name
            if (WIDE_VIEW and name.startswith('_') and name not in self.vars and name[1:] in self.vars
                    and self.vars[name[1:]][1] == 'guest' and self.vars[name[1:]][0].kind == 'array'
                    and self.vars[name[1:]][0].bytes() < 16):
                # _local_120: Ghidra's 16-byte view of the 8-byte stack array local_120 (a vector read from or
                # stored to its address: 8265DC68, the wheel geometry, 82573630; 8 Dec): those 16 bytes in memory
                return ('mem', 'uint32_t(sp + %d)' % self.vars[name[1:]][2], T('array', 16, to=T('int', 1, False), n=16))
            if name in self.vars:
                t, where, off = self.vars[name]
                if where == 'reg':
                    return ('r', reg_read(off[0], off[1], t), t)
                if where == 'guest':
                    return ('mem', 'uint32_t(sp + %d)' % off, t)
                return ('var', 'v_' + name, t)
            if name in self.names:
                return ('fn', self.names[name], T('func'))
            if name in self.globals and self.globals[name][0] in self.known:
                # a function Ghidra lists as a global (an undefined byte at its address): used as a value, its address
                return ('fn', self.globals[name][0], T('func'))
            if name in self.globals:
                addr, g = self.globals[name]
                t = self.gtype(g)
                return ('mem', '0x%08Xu' % addr, t)
            if name in ('true', 'false'):
                return ('r', name, T('bool'))
            sk = re.fullmatch(r'_([iu])Stack([0-9a-f]{8})', name)
            if sk:
                # Ghidra's _iStack00000010: the stack slot at that offset from the entry r1, read at another size than
                # it declared (here: a 32-bit int)
                off = int(sk.group(2), 16)
                off = off - (1 << 32) if off & 0x80000000 else off
                return ('mem', 'uint32_t(sp + %d)' % off, T('int', 4, sk.group(1) == 'i'))
            raise Reject('unknown name ' + name)
        if isinstance(n, c_ast.Cast):
            t = type_of(n.to_type)
            if (getattr(self, 'fround', False) and t.kind == 'float' and isinstance(n.expr, c_ast.Cast)
                    and type_of(n.expr.to_type).kind == 'int' and type_of(n.expr.to_type).size == 8):
                # (double)(longlong)x where the function does fctid then fcfid: fctid rounds as FPSCR says (to
                # nearest), not toward zero as a C cast does; Ghidra prints both as (longlong). 8242D9F8 (sin)
                # reduced its argument by trunc instead of round: 16% of its calls wrong (11 Dec)
                xc, xt = self.rv(n.expr.expr)
                if xt.kind == 'float':
                    return ('r', '%s(std::nearbyint(double(%s)))' % (t.cpp(), xc), t)
            if t.kind == 'void':
                keep, self.void_ok = getattr(self, 'void_ok', False), True
                try:
                    code, _ = self.rv(n.expr)
                finally:
                    self.void_ok = keep
                return ('r', '(void)(%s)' % code, t)
            if is_vec16(t):
                code, st = self.vrv(n.expr)
                return ('r', self.as_vec(code, st), VEC)
            if t.kind == 'float' and isinstance(n.expr, c_ast.FuncCall):
                # (float)call(): what's in f1 is the float, whatever integer type Ghidra gave the callee's return
                code, st = self.call(n.expr, T('float', 8), as_float=True)[1:]  # an indirect call has no known return: f1
                return ('r', '%s(%s)' % (t.cpp(), code), t)
            if t.kind == 'int' and t.size == 8 and isinstance(n.expr, c_ast.ID):
                # a 32-bit parameter used as 64 bits: the original's 64-bit instruction reads the whole register,
                # whose top half Ghidra doesn't know (it sign-extended a pointer in 8237E0D8)
                w = self.wide.get(n.expr.name)
                v = self.vars.get(n.expr.name)
                if w is None and v and v[1] == 'reg' and v[2][0] == 'r' and v[2][1] not in self.extended:
                    w = 'ctx.r%d.u64' % self.vars[n.expr.name][2][1]
                if w is not None:
                    return ('r', '%s(%s)' % (t.cpp(), w), t)
            if isinstance(n.expr, c_ast.FuncCall) and t.kind in ('int', 'ptr'):
                # (T)call() of a callee Ghidra calls void (or an indirect one): the caller reads r3. Before 30 Nov
                # this read the block's last expression, the frame restore: the value was sp.
                code, st = self.call(n.expr, t)[1:]
                if st.kind == 'void':
                    raise Reject('value of a call without a known return')
            else:
                v = self.ex(n.expr)
                if v[0] == 'fn':
                    return ('r', '0x%08Xu' % v[1], t)
                code, st = self.rv(n.expr)
            if not t.scalar():
                raise Reject('cast to ' + t.kind)
            if st.kind == 'float' and t.kind == 'ptr':
                raise Reject('float to pointer')
            if t.kind == 'float' and st.kind == 'int' and st.raw and t.size != st.size:
                # raw bits of another size than the float (21 Dec, 8266A198/826635B8 in the car step):
                if st.size == 8:
                    # (float)_local_70 of an 8-byte stack slot: the original's std/lfd/fcfid, a conversion of the
                    # 64-bit integer
                    return ('r', '%s(int64_t(%s))' % (t.cpp(), code), t)
                if st.size == 4 and t.size == 8:
                    # (double)local_e0._0_4_: lfs, the single's bits widened
                    return ('r', 'double(std::bit_cast<float>(uint32_t(%s)))' % code, t)
            if (t.kind == 'float' and st.kind == 'int' and st.raw) or (st.kind == 'float' and t.kind == 'int' and t.raw):
                if t.size != st.size:
                    raise Reject('reinterpret between sizes')
                return ('r', 'std::bit_cast<%s>(%s(%s))' % (t.cpp(), st.cpp(), code), t)
            if t.kind == 'float' and st.kind == 'int':
                # an int-to-float cast of a 4-byte memory read: a reinterpretation where the original's conversions
                # (fcfid) are all the other casts (82675708: one fcfid, (float)(longlong)(int)uVar3; its
                # (float)param_r3[1] are lfs). Counted here; lift() runs again with reinterp_mem when they add up.
                memread = t.size == st.size and (isinstance(n.expr, c_ast.ArrayRef) or (isinstance(n.expr, c_ast.UnaryOp) and n.expr.op == '*'))
                if memread:
                    self.i2f_mem += 1
                    if self.reinterp_mem:
                        return ('r', 'std::bit_cast<%s>(%s(%s))' % (t.cpp(), st.cpp(), code), t)
                else:
                    self.i2f_other += 1
            if (t.size == st.size and not isinstance(n.expr, c_ast.Constant)
                    and ((t.kind == 'float' and st.kind == 'int' and not self.convs[0])
                         or (t.kind == 'int' and st.kind == 'float' and not self.convs[1]))):
                # a conversion the original never makes: Ghidra's cast is a reinterpretation of the bits
                return ('r', 'std::bit_cast<%s>(%s(%s))' % (t.cpp(), st.cpp(), code), t)
            if self.mulint and t.kind == 'int' and st.kind == 'float' and st.size == 8 and isinstance(n.expr, c_ast.BinaryOp) and n.expr.op == '*':
                # fmuls then fctidz/fctiwz: Ghidra's C has the product in double and loses its rounding to single, so a
                # product just under an integer truncated one lower (21 Dec: 8265F878's table index, 5 of 156,359)
                code = 'float(%s)' % code
            return ('r', '%s(%s)' % (t.cpp(), code), t)
        if isinstance(n, c_ast.UnaryOp):
            return self.unary(n)
        if isinstance(n, c_ast.BinaryOp):
            return self.binary(n)
        if isinstance(n, c_ast.Assignment):
            return ('r',) + self.assign(n, False)
        if isinstance(n, c_ast.ArrayRef):
            base_code, bt = self.rv(n.name)
            if bt.kind != 'ptr':
                raise Reject('index of ' + bt.kind)
            ic, it = self.rv(n.subscript)
            return ('mem', 'uint32_t(%s + int64_t(%s) * %d)' % (base_code, ic, bt.to.bytes()), bt.to)
        if isinstance(n, c_ast.TernaryOp):
            c, _ = self.rv(n.cond)
            a, at = self.rv(n.iftrue)
            b, bt = self.rv(n.iffalse)
            t = at if at.kind == 'ptr' else promote(at, bt) if at.kind != bt.kind or at.size != bt.size else at
            return ('r', '((%s) ? %s(%s) : %s(%s))' % (c, t.cpp(), a, t.cpp(), b), t)
        if isinstance(n, c_ast.FuncCall):
            return self.call(n, None)
        if isinstance(n, c_ast.StructRef):
            # Ghidra's piece of a value: x._4_4_ is bytes 4-7 of it in memory order (big-endian: the low half of 8)
            m = re.fullmatch(r'_(\d+)_(\d+)_', n.field.name) if n.type == '.' else None
            if not m:
                raise Reject('expression StructRef')
            off, size = int(m.group(1)), int(m.group(2))
            e = self.ex(n.name)
            if e[0] == 'mem' and size in (1, 2, 4, 8) and (e[2].kind in ('array', 'struct', 'opaque', 'float') or not e[2].scalar()
                                                            or off + size > e[2].bytes()
                                                            or (PIECE_LOAD and e[2].kind == 'int' and size < e[2].bytes())):
                # (21 Dec, PIECE_LOAD: also a piece of an integer in memory: its own bytes, not the whole read and
                # shifted, which read bytes the original hadn't written yet (82573630's uStack_78._0_4_, a "stack"
                # difference) and lost Ghidra's raw type (the piece was converted in float arithmetic))
                # a piece of something in memory (s__UUUelement_82119984._0_4_: a global Ghidra typed as a 1-byte char
                # of a string, read as a float, 4 bytes, by 826660C8, the tyre force candidate, 8 Dec): those bytes at
                # that address, as bits, whatever Ghidra's type
                rt = T('int', size, False, raw=True)
                return ('r', 'lift::Load<%s>(base, uint32_t(%s + %d))' % (rt.cpp(), e[1], off), rt)
            code, t = self.vrv(n.name)
            if t.kind == 'vec' and size in (1, 2, 4, 8) and off + size <= 16:
                rt = T('int', size, False, raw=True)  # bits of a vector (a float assigned from them takes the bits)
                return ('r', '%s(%s >> %d)' % (rt.cpp(), code, 8 * (16 - off - size)), rt)
            if t.kind == 'float' and size in (1, 2, 4) and off + size <= t.size:
                # a piece of a float (local_e0._0_4_ of a double: 826635B8, 8242F278, 8 Dec): its bits
                code, t = 'std::bit_cast<uint%d_t>(%s(%s))' % (8 * t.size, t.cpp(), code), T('int', t.size, False)
            if t.kind not in ('int', 'ptr') or size not in (1, 2, 4) or off + size > t.bytes():
                raise Reject('piece of ' + t.kind)
            rt = T('int', size, False, raw=t.kind == 'int' and t.raw and PIECE_LOAD)  # (a piece of raw bits is raw bits)
            return ('r', '%s(uint64_t(%s) >> %d)' % (rt.cpp(), code, 8 * (t.bytes() - off - size)), rt)
        if isinstance(n, c_ast.ExprList):
            keep = getattr(self, 'void_ok', False)
            parts = []
            for i, e in enumerate(n.exprs):
                self.void_ok = keep or i < len(n.exprs) - 1  # all but the last are thrown away
                try:
                    parts.append(self.rv(e))
                finally:
                    self.void_ok = keep
            return ('r', '(' + ', '.join(p[0] for p in parts) + ')', parts[-1][1])
        raise Reject('expression ' + type(n).__name__)

    def gtype(self, g):
        t = g['type'].strip()
        stars = t.count('*')
        base_name = t.replace('*', '').strip()
        if '[' in base_name or base_name in ('string', 'TerminatedCString', 'unicode', 'TerminatedUnicode'):
            # an array (a string): used as a value, its address
            return T('array', to=T('int', 1, True), n=max(1, g['size']))
        bt = named_type(base_name.split())
        if bt.kind == 'opaque':
            bt.size = g['size'] if not stars else 0
        for _ in range(stars):
            bt = T('ptr', to=bt)
        return bt

    def unary(self, n):
        op = n.op
        if op == '*':
            v = self.ex(n.expr)
            if v[0] == 'fn':
                return v
            code, t = self.rv(n.expr)
            if t.kind != 'ptr':
                raise Reject('deref of ' + t.kind)
            if t.to.kind == 'func':
                return ('fptr', code, t.to)
            return ('mem', code, t.to)
        if op == '&':
            v = self.ex(n.expr)
            if v[0] == 'mem':
                return ('r', 'uint32_t(%s)' % v[1], T('ptr', to=v[2]))
            if v[0] == 'fn':
                return ('r', '0x%08Xu' % v[1], T('ptr', to=T('func')))
            raise Reject('address of a host variable')
        if op == 'sizeof':
            raise Reject('sizeof')
        if op in ('p++', 'p--', '++', '--'):
            v = self.ex(n.expr)
            d = '+' if '+' in op else '-'
            post = op.startswith('p')
            t = v[2]
            step = str(t.to.bytes()) if t.kind == 'ptr' else '1'
            if v[0] == 'var':
                if t.kind == 'ptr':
                    if post:
                        tmp = self.fresh()
                        return ('r', '({ uint32_t %s = %s; %s = uint32_t(%s %s %s); %s; })' % (tmp, v[1], v[1], v[1], d, step, tmp), t)
                    return ('r', '(%s = uint32_t(%s %s %s))' % (v[1], v[1], d, step), t)
                return ('r', ('%s%s' % (v[1], d * 2)) if post else ('%s%s' % (d * 2, v[1])), t)
            if v[0] == 'mem':
                a, o, w = self.fresh(), self.fresh(), self.fresh()
                return ('r', '({ uint32_t %s = %s; %s %s = lift::Load<%s>(base, %s); %s %s = %s(%s %s %s); lift::Store<%s>(base, %s, %s); %s; })' % (
                    a, v[1], t.cpp(), o, t.cpp(), a, t.cpp(), w, t.cpp(), o, d, step, t.cpp(), a, w, o if post else w), t)
            raise Reject('increment of ' + v[0])
        code, t = self.rv(n.expr)
        if t.kind == 'vec':
            if op == '~':
                return ('r', '(~%s)' % code, VEC)
            raise Reject('vector unary ' + op)
        if op == '!':
            return ('r', '(!(%s))' % code, T('int', 4, True))
        if op in ('-', '~', '+'):
            rt = promote(t, t) if t.kind != 'ptr' else U32
            return ('r', '(%s%s(%s))' % (op, rt.cpp(), code), rt)
        raise Reject('unary ' + op)

    def render_sums(self, out):
        """'@SUMn@' -> the sum's products in the order of a matching fmuls/fmadds chain, rounded as each instruction
        rounds (float after the multiply, after each multiply-add from double); else in Ghidra's order, float
        arithmetic, as before"""
        def keys(term):
            a, b = self.prod_ops[term]
            ka, kb = load_key(a), load_key(b)
            return frozenset((ka, kb)) if ka and kb else None

        def render(ph):
            terms = self.sums[ph]
            ks = [keys(t) for t in terms]
            if all(ks):
                for ch in self.fchains:
                    if sorted(map(sorted, ch)) == sorted(map(sorted, ks)) and len(set(ch)) == len(ch):
                        by = dict(zip(ks, terms))
                        code = 'float(%s)' % self.products[by[ch[0]]]
                        for k in ch[1:]:
                            code = 'float(%s + double(%s))' % (self.products[by[k]], code)
                        self.matched_sums += 1
                        return code
            if FUSED_TREE and ph in getattr(self, 'sumtree', {}):
                # no chain matched: Ghidra's nesting, each + an fmadds (tmp = fA*fC, then tmp + fB): the left product
                # exact, a right product (an fmuls) rounded (21 Dec: 82573570, the 3x3 transform, flattened
                # A*x + (B*y + C*z) and rounded every product)
                a, b = self.sumtree[ph]
                left = '(%s)' % self.products[a] if a in self.products else 'double(%s)' % sub(a)
                return 'float(%s + double(%s))' % (left, sub(b))
            return '(' + ' + '.join(terms) + ')'

        def sub(code):
            return render(code) if code in self.sums else code
        self.matched_sums = 0
        rendered = {ph: render(ph) for ph in self.sums}
        fixed = []
        for line in out:
            while '@SUM' in line:
                line = re.sub(r'@SUM\d+@', lambda m: rendered[m.group(0)], line)
            fixed.append(line)
        return fixed

    def vrv(self, n):
        """(code, T) of a value used as a vector: a 16-byte array in guest memory (a stack slot) is loaded as one"""
        v = self.ex(n)
        if v[0] == 'mem' and is_vec16(v[2]):
            self.vmx = True
            return 'lift::LoadV(base, %s)' % v[1], VEC
        return self.rv_of(v)  # (evaluated once: twice per level is exponential in the nesting)

    def as_vec(self, code, t):
        """a value as a lift::V128: a vector as it is, an integer zero-extended from its own size (Ghidra's view)"""
        if t.kind == 'vec':
            return code
        if t.kind in ('int', 'bool'):
            u = 'uint32_t' if t.kind == 'bool' else T('int', t.size, False).cpp()
            return 'lift::V128(%s(%s))' % (u, code)
        raise Reject('vector from ' + t.kind)

    def float_bits(self, x):
        """(ulonglong)a_double under a bitwise operator: its bits (Ghidra's cast for a reinterpretation; a function
        that also converts, with fctid, made it a conversion: 8242F088 tested 10.0's exponent as 10, 11 Dec)"""
        if isinstance(x, c_ast.Cast):
            tt = type_of(x.to_type)
            if tt.kind == 'int' and tt.size in (4, 8):
                ic, it = self.rv(x.expr)
                if it.kind == 'float' and it.size == tt.size:
                    u = T('int', tt.size, False)
                    return 'std::bit_cast<%s>(%s(%s))' % (u.cpp(), it.cpp(), ic), u
        return None

    def binary(self, n):
        op = n.op
        def big_mask(x):
            # a constant mask above 32 bits (0x7ff0000000000000: the exponent) is about a double's bits; a small one
            # ((longlong)dVar2 & 1U: the quadrant's parity in sin/cos) is about its converted value (11 Dec: treating
            # that as bits flipped sin's sign on 29% of calls)
            v = x.value.rstrip('uUlL') if isinstance(x, c_ast.Constant) and x.type == 'int' else None
            try:
                return v is not None and int(v, 0) >= 1 << 32
            except ValueError:
                return False
        if op in ('&', '|', '^') and FLOAT_BITS and (big_mask(n.left) or big_mask(n.right)):
            fa, fb = self.float_bits(n.left), self.float_bits(n.right)
            if fa or fb:
                a, at = fa or self.vrv(n.left)
                b, bt = fb or self.vrv(n.right)
                rt = promote(at, bt)
                return ('r', '(%s(%s) %s %s(%s))' % (rt.cpp(), a, op, rt.cpp(), b), rt)
        a, at = self.vrv(n.left)
        b, bt = self.vrv(n.right)
        if at.kind == 'vec' or bt.kind == 'vec':
            self.vmx = True
            if op in ('&', '|', '^'):
                return ('r', '(%s %s %s)' % (self.as_vec(a, at), op, self.as_vec(b, bt)), VEC)
            if op in ('<<', '>>') and at.kind == 'vec' and bt.kind == 'int':
                return ('r', '(%s %s int(%s))' % (a, op, b), VEC)
            raise Reject('vector ' + op)
        if op in ('+', '-', '*', '/', '==', '!=', '<', '>', '<=', '>='):
            # Ghidra's undefinedN (raw bits) in float arithmetic is that float's bits: a conversion would be printed
            # as a cast. (82576538, a vector clamp: param_v1._0_4_ - (float)param_f1 compared the lane's bits as an
            # integer, 1.1e9, and returned the bound 20000 for every lane; 581 wrong of 72,852, 21 Dec)
            if at.kind == 'float' and bt.kind == 'int' and bt.raw and bt.size == at.size:
                b, bt = 'std::bit_cast<%s>(%s(%s))' % (at.cpp(), bt.cpp(), b), at
            elif bt.kind == 'float' and at.kind == 'int' and at.raw and at.size == bt.size:
                a, at = 'std::bit_cast<%s>(%s(%s))' % (bt.cpp(), at.cpp(), a), bt
        if op in ('&&', '||'):
            return ('r', '(%s %s %s)' % (a, op, b), T('int', 4, True))
        if op in ('==', '!=', '<', '>', '<=', '>='):
            if at.kind == 'ptr' or bt.kind == 'ptr':
                return ('r', '(uint32_t(%s) %s uint32_t(%s))' % (a, op, b), T('int', 4, True))
            return ('r', '(%s %s %s)' % (a, op, b), T('int', 4, True))
        if op in ('+', '-') and at.kind == 'ptr' and bt.kind == 'ptr':
            if op == '+':
                raise Reject('pointer + pointer')
            return ('r', '(int32_t(%s - %s) / %d)' % (a, b, at.to.bytes()), I32)
        if op in ('+', '-') and at.kind == 'ptr':
            return ('r', 'uint32_t(%s %s int64_t(%s) * %d)' % (a, op, b, at.to.bytes()), at)
        if op == '+' and bt.kind == 'ptr':
            return ('r', 'uint32_t(%s + int64_t(%s) * %d)' % (b, a, bt.to.bytes()), bt)
        if at.kind == 'ptr':
            a, at = 'uint32_t(%s)' % a, U32
        if bt.kind == 'ptr':
            b, bt = 'uint32_t(%s)' % b, U32
        if op in ('<<', '>>'):
            rt = promote(at, at)
            return ('r', '(%s %s %s)' % (a, op, b), rt)
        rt = promote(at, bt)
        if getattr(self, 'fused', False) and rt.kind == 'float' and rt.size == 4 and at.kind == 'float' and bt.kind == 'float':
            # single-precision multiply-add (fmadds, fmsubs, fnm*s) as XenonRecomp emits it: the product exact in double,
            # the sum rounded to double, then to float, where C float arithmetic rounds to float twice (2 Dec: 35% of
            # the float functions that differ have these instructions, 14% of those that pass). In a function with
            # any of them a float product is float(double(a) * double(b)) (the same value: a product of floats is
            # exact in double), and a sum or difference with such a product rounds once from double.
            if op == '*':
                code = 'float(double(%s) * double(%s))' % (a, b)
                self.products[code] = 'double(%s) * double(%s)' % (a, b)  # (exactly the codes emitted here)
                self.prod_ops[code] = (a, b)
                return ('r', code, rt)
            if op == '+':
                ta = self.sums.get(a) or ([a] if a in self.products else None)
                tb = self.sums.get(b) or ([b] if b in self.products else None)
                if ta and tb:
                    # a sum of products: written out at the end, in the instructions' order if a chain matches
                    ph = '@SUM%d@' % len(self.sums)
                    self.sums[ph] = ta + tb
                    if not hasattr(self, 'sumtree'):
                        self.sumtree = {}
                    self.sumtree[ph] = (a, b)  # Ghidra's nesting, for when no chain matches
                    return ('r', ph, rt)
            if op in ('+', '-'):
                pa, pb = self.products.get(a), self.products.get(b)
                if op == '-' and pa:
                    # a - b: the fused product is the left one (fmsubs/fnmsubs compute tmp = fA*fC, then tmp - fB, and
                    # Ghidra doesn't reorder a difference); a product on the right is an fmuls, rounded (21 Dec: the
                    # cross products a*b - c*d rounded both, and 82575A60's x - f5*f2, an fsubs of an fmuls, rounded
                    # neither)
                    return ('r', 'float((%s) - double(%s))' % (pa, b), rt)
                if op == '-' and pb:
                    return ('r', '(%s - %s)' % (a, b), rt)
                if pa and not pb:
                    return ('r', 'float((%s) %s double(%s))' % (pa, op, b), rt)
                if pb and not pa and not FUSED_LEFT_ONLY:
                    return ('r', 'float(double(%s) %s (%s))' % (a, op, pb), rt)
        if op in ('+', '-', '*', '/', '%', '&', '|', '^'):
            return ('r', '(%s %s %s)' % (a, op, b), rt)
        raise Reject('binary ' + op)

    def assign(self, n, statement):
        """(code, T) of an assignment"""
        lv = n.lvalue
        if isinstance(lv, c_ast.ID) and lv.name in getattr(self, 'aliased', {}):
            self.vars[lv.name] = self.aliased.pop(lv.name)  # assigned again: an ordinary variable from here
        if (WIDE_VIEW and statement and n.op == '=' and isinstance(lv, c_ast.ID) and isinstance(n.rvalue, c_ast.ID)
                and n.rvalue.name.startswith('_') and n.rvalue.name not in self.vars
                and lv.name in self.vars and self.vars[lv.name][1] == 'host'
                and (self.vars[lv.name][0].kind == 'vec' or is_vec16(self.vars[lv.name][0]))):
            # auVar20 = _local_120, a vector Ghidra reads from a wide view (8265DC68, the
            # wheel geometry): Ghidra prints the read before the stores into local_120 that the original makes first
            # (its lvx comes after them), so the variable reads that memory where it's used instead of a copy here
            e = self.ex(n.rvalue)
            if e[0] == 'mem':
                m = re.fullmatch(r'uint32_t\(sp \+ (-?\d+)\)', e[1])
                if m:
                    # (until its next assignment: Ghidra reuses the variable, 19 assignments in 8265DC68)
                    if not hasattr(self, 'aliased'):
                        self.aliased = {}
                    self.aliased[lv.name] = self.vars[lv.name]
                    self.vars[lv.name] = (e[2], 'guest', int(m.group(1)))
                    return '(void)0', VEC
        lv = n.lvalue
        if (isinstance(lv, c_ast.ID) and lv.name.startswith('_') and n.op == '=' and lv.name[1:] in self.vars
                and self.vars[lv.name[1:]][1] == 'guest'):
            # Ghidra's _uStack00000020 = (longlong)x: a store wider than the variable it declared there (a varargs
            # spill, 821E0368): the value's own size, at the variable's stack slot
            addr = self.ex(c_ast.ID(lv.name[1:]))[1]
            if WIDE_VIEW and statement:
                try:
                    vc, vt = self.vrv(n.rvalue)
                except Reject:
                    vt = None
                if vt is not None and (vt.kind == 'vec' or is_vec16(vt)):
                    # _local_120 = a vector: 16 bytes at the variable's slot (8265DC68, 8266AEB8, 8 Dec)
                    self.vmx = True
                    return 'lift::StoreV(base, %s, %s)' % (addr, self.as_vec(vc, vt)), VEC
            rc, rt = self.rv(n.rvalue)
            if not rt.scalar() or rt.kind == 'bool' or rt.size not in (1, 2, 4, 8):
                raise Reject('wide store of ' + rt.kind)
            if statement:
                return 'lift::Store<%s>(base, %s, %s(%s))' % (rt.cpp(), addr, rt.cpp(), rc), rt
            raise Reject('wide store as a value')
        pm = re.fullmatch(r'_(\d+)_(\d+)_', lv.field.name) if isinstance(lv, c_ast.StructRef) and lv.type == '.' else None
        if pm:
            # Ghidra's piece of a vector, assigned (auVar7._8_4_ = local_10: a vector built from the floats a load
            # reads): bytes off..off+size in memory order, the rest kept
            vv = self.ex(lv.name)
            off, size = int(pm.group(1)), int(pm.group(2))
            whole = 16 if vv[2].kind == 'vec' or is_vec16(vv[2]) else vv[2].bytes() if vv[2].scalar() else 0
            if vv[0] == 'mem' and vv[2].kind == 'array':
                whole = vv[2].bytes()  # a piece of a stack array (auStack_c0._60_4_ = x, 82665208: wheel contact, 8 Dec)
            if vv[0] == 'var' and vv[2].kind == 'vec' and n.op == '=' and size not in (1, 2, 4, 8) and off + size <= 16:
                # a wider piece (auVar3._4_12_ = auStack_1c: 12 bytes of a stack array): the bytes in memory order
                src = self.ex(n.rvalue)
                if src[0] != 'mem' or src[2].kind != 'array' or src[2].bytes() != size:
                    raise Reject('assignment to a wide piece')
                self.vmx = True
                return '(%s = lift::vmx::SetPiece(%s, %d, %d, lift::vmx::LoadBytes(base, %s, %d)))' % (
                    vv[1], vv[1], 8 * (16 - off - size), 8 * size, src[1], size), VEC
            if n.op != '=' or size not in (1, 2, 4, 8) or off + size > whole:
                raise Reject('assignment to a piece')
            mem = vv[0] == 'mem'
            if not mem and vv[0] == 'var' and vv[2].kind == 'float' and n.op == '=' and size in (1, 2, 4) and off + size <= vv[2].size:
                # a piece of a float variable assigned (local_e0._0_4_ = x of a double): its bits with that piece
                # replaced (826635B8, 8 Dec)
                rc, rt = self.rv(n.rvalue)
                u = 'uint%d_t' % (8 * size)
                bits = ('std::bit_cast<%s>(%s(%s))' % (u, rt.cpp(), rc) if rt.kind == 'float' and rt.size == size
                        else '%s(%s)' % (u, rc) if rt.kind in ('int', 'ptr', 'bool') else None)
                if bits is None:
                    raise Reject('piece from ' + rt.kind)
                W = 'uint%d_t' % (8 * vv[2].size)
                sh = 8 * (vv[2].size - off - size)
                mask = ((1 << (8 * size)) - 1) << sh
                return '(%s = std::bit_cast<%s>(%s((std::bit_cast<%s>(%s) & ~%s(0x%xull)) | (%s(%s) << %d))))' % (
                    vv[1], vv[2].cpp(), W, W, vv[1], W, mask, W, bits, sh), vv[2]
            if not mem and (vv[0] != 'var' or vv[2].kind not in ('vec', 'int')):
                raise Reject('assignment to a piece')
            rc, rt = self.rv(n.rvalue)
            u = 'uint%d_t' % (8 * size)
            if rt.kind == 'float':
                if rt.size == 8 and size == 4:
                    # a double into a 4-byte piece: the original rounds it to single first (frsp; 82662E48's
                    # auVar8._0_4_ = DAT / SQRT(x), 21 Dec)
                    rc, rt = 'float(%s)' % rc, T('float', 4)
                if rt.size != size:
                    raise Reject('piece of a float between sizes')
                bits = 'std::bit_cast<%s>(%s(%s))' % (u, rt.cpp(), rc)
            elif rt.kind in ('int', 'ptr', 'bool'):
                bits = '%s(%s)' % (u, rc)
            else:
                raise Reject('piece from ' + rt.kind)
            if mem:
                # a piece of a variable in guest memory (local_100._0_4_ = x): its bytes, big-endian, at their address
                if not statement:
                    raise Reject('piece store as a value')
                return 'lift::Store<%s>(base, uint32_t(%s + %d), %s)' % (u, vv[1], off, bits), T('int', size, False)
            sh = 8 * (whole - off - size)
            if vv[2].kind == 'int':
                t = vv[2]
                mask = ((1 << (8 * size)) - 1) << sh
                return '(%s = %s((uint64_t(%s) & ~0x%xull) | (uint64_t(%s) << %d)))' % (
                    vv[1], t.cpp(), vv[1], mask, bits, sh), t
            self.vmx = True
            return '(%s = lift::vmx::SetPiece(%s, %d, %d, lift::V128(%s)))' % (vv[1], vv[1], sh, 8 * size, bits), VEC
        if isinstance(lv, c_ast.ID) and n.op == '=' and re.fullmatch(r'_[iu]Stack[0-9a-f]{8}', lv.name):
            # Ghidra's _uStack00000018 = (longlong)x: the slot written at the value's size, as it's read back (824481B0:
            # std r4,24(r1) ... ld r11,24(r1); stored as 4 bytes, the 8-byte read took a stale low word, 5 Dec)
            rc, rt = self.rv(n.rvalue)
            if rt.kind in ('int', 'float') and rt.size == 8:
                if not statement:
                    raise Reject('wide store as a value')
                return 'lift::Store<%s>(base, %s, %s(%s))' % (rt.cpp(), self.ex(lv)[1], rt.cpp(), rc), rt
        lhs = self.ex(n.lvalue)
        t = lhs[2]
        if lhs[0] == 'mem' and is_vec16(t):
            t = VEC  # a vector into a 16-byte stack slot (or array)
        if t.kind == 'vec' and lhs[0] in ('var', 'mem'):
            if n.op != '=':
                raise Reject('vector ' + n.op)
            if isinstance(n.rvalue, c_ast.FuncCall):
                rc, rt = self.call(n.rvalue, t)[1:]
            else:
                rc, rt = self.vrv(n.rvalue)
            rc = self.as_vec(rc, rt)
            self.vmx = True
            if lhs[0] == 'var':
                return '(%s = %s)' % (lhs[1], rc), t
            if statement:
                return 'lift::StoreV(base, %s, %s)' % (lhs[1], rc), t
            raise Reject('vector store as a value')
        if lhs[0] not in ('var', 'mem') or not t.scalar():  # (registers read in place are 'r')
            raise Reject('assignment to ' + lhs[0] + ' ' + t.kind)
        wide = isinstance(n.rvalue, c_ast.ID) and re.fullmatch(r'_[iu]Stack[0-9a-f]{8}', n.rvalue.name)
        if isinstance(n.rvalue, c_ast.FuncCall):
            rc, rt = self.call(n.rvalue, t)[1:]
        elif wide and n.op == '=' and t.kind in ('int', 'float') and t.size == 8:
            # Ghidra's _uStack00000030 read into 8 bytes (824BCA20: *plVar3 = _uStack00000030, the r6 it stored
            # whole): the slot at the size it's read at, not 32 bits (which zeroed the top half)
            rc, rt = 'lift::Load<%s>(base, %s)' % (t.cpp(), self.ex(n.rvalue)[1]), t
        else:
            rc, rt = self.rv(n.rvalue)
        if (t.kind == 'int' and t.raw and rt.kind == 'float') or (t.kind == 'float' and rt.kind == 'int' and rt.raw):
            # Ghidra's undefinedN holds bits: a float stored into one (828E1A00's double into an undefined8) keeps them
            if t.size != rt.size:
                raise Reject('reinterpret between sizes')
            rc, rt = 'std::bit_cast<%s>(%s(%s))' % (t.cpp(), rt.cpp(), rc), t
        if n.op != '=':
            op = n.op[:-1]
            if t.kind == 'ptr' and op in ('+', '-'):
                rc = '(%s) * %d' % (rc, t.to.bytes())
            cur = lhs[1] if lhs[0] == 'var' else None
            if lhs[0] == 'var':
                return '(%s = %s(%s %s (%s)))' % (lhs[1], t.cpp(), lhs[1], op, rc), t
            a = self.fresh()
            w = self.fresh()
            return '({ uint32_t %s = %s; %s %s = %s(lift::Load<%s>(base, %s) %s (%s)); lift::Store<%s>(base, %s, %s); %s; })' % (
                a, lhs[1], t.cpp(), w, t.cpp(), t.cpp(), a, op, rc, t.cpp(), a, w, w), t
        if lhs[0] == 'var':
            return '(%s = %s(%s))' % (lhs[1], t.cpp(), rc), t
        if statement:
            return 'lift::Store<%s>(base, %s, %s(%s))' % (t.cpp(), lhs[1], t.cpp(), rc), t
        a, w = self.fresh(), self.fresh()
        return '({ uint32_t %s = %s; %s %s = %s(%s); lift::Store<%s>(base, %s, %s); %s; })' % (
            a, lhs[1], t.cpp(), w, t.cpp(), rc, t.cpp(), a, w, w), t

    def builtin(self, n):
        """Ghidra's p-code helpers in its C, or None if this isn't one"""
        if not isinstance(n.name, c_ast.ID):
            return None
        name = n.name.name
        args = n.args.exprs if n.args else []
        m = re.fullmatch(r'(ZEXT|SEXT)(\d)(\d+)', name)
        if m:
            code, t = self.rv(args[0])
            src, dst = int(m.group(2)), int(m.group(3))
            if dst == 16 and src in (1, 2, 4, 8):
                self.vmx = True
                if m.group(1) == 'SEXT':
                    return ('r', 'lift::V128(__int128(%s(%s)))' % (T('int', src, True).cpp(), code), VEC)
                return ('r', 'lift::V128(%s(%s))' % (T('int', src, False).cpp(), code), VEC)
            if dst > 8 or src > 8:
                raise Reject('vector-sized ' + name)
            signed = m.group(1) == 'SEXT'
            st, dt = T('int', src, signed), T('int', dst, signed)
            return ('r', '%s(%s(%s))' % (dt.cpp(), st.cpp(), code), dt)
        if name == 'CONCAT88':
            a, b = self.rv(args[0])[0], self.rv(args[1])[0]
            self.vmx = True
            return ('r', '(lift::V128(uint64_t(%s)) << 64 | lift::V128(uint64_t(%s)))' % (a, b), VEC)
        m = re.fullmatch(r'SUB16(\d)', name)
        if m:
            size = int(m.group(1))
            if size not in (1, 2, 4, 8):
                raise Reject('odd-sized ' + name)
            code, t = self.rv(args[0])
            off = self.rv(args[1])[0]
            k = int(off.split('(')[-1].rstrip('u)'), 16) if 'x' in off else None
            if k is None:
                raise Reject('SUB with a variable offset')
            # bits of a vector: raw, so a float assigned from them takes the bits (Ghidra's SUB164(v,0) into a float)
            return ('r', '%s(%s >> %d)' % (T('int', size, False).cpp(), self.as_vec(code, t), 8 * k), T('int', size, False, raw=True))
        m = re.fullmatch(r'CONCAT(\d)(\d)', name)
        if m:
            hi, lo = int(m.group(1)), int(m.group(2))
            if hi + lo not in (2, 4, 8) or hi not in (1, 2, 4) or lo not in (1, 2, 4):
                raise Reject('odd-sized ' + name)
            a, b = self.rv(args[0])[0], self.rv(args[1])[0]
            t = T('int', hi + lo, False)
            return ('r', '%s((%s(uint%d_t(%s)) << %d) | uint%d_t(%s))' % (t.cpp(), t.cpp(), hi * 8, a, lo * 8, lo * 8, b), t)
        m = re.fullmatch(r'SUB(\d)(\d)', name)
        if m:
            size = int(m.group(2))
            if size not in (1, 2, 4, 8):
                raise Reject('odd-sized ' + name)
            code, t = self.rv(args[0])
            k = int(self.rv(args[1])[0].split('(')[-1].rstrip('u)'), 16) if 'x' in self.rv(args[1])[0] else None
            if k is None:
                raise Reject('SUB with a variable offset')
            src = T('int', int(m.group(1)), False)
            rt = T('int', size, False)
            if t.kind == 'float' and t.size == src.size:
                # SUB84(a double, 0): a piece of its bits, not of its value converted (8242F088, 11 Dec)
                return ('r', '%s(std::bit_cast<%s>(%s(%s)) >> %d)' % (rt.cpp(), src.cpp(), t.cpp(), code, 8 * k), rt)
            return ('r', '%s(%s(%s) >> %d)' % (rt.cpp(), src.cpp(), code, 8 * k), rt)
        if name in VMX:
            h, nv, ni, fl = VMX[name]
            if len(args) != nv + ni:
                raise Reject('%s with %d arguments' % (name, len(args)))
            vals = [self.vrv(a) for a in args[:nv]] + [self.rv(a) for a in args[nv:]]
            parts = [self.as_vec(c, t) for c, t in vals[:nv]]
            for c, t in vals[nv:]:
                if t.kind != 'int':
                    raise Reject(name + ' immediate of ' + t.kind)
                parts.append('int32_t(%s)' % c if h in ('Spltisw', 'Spltisb') else 'uint32_t(%s)' % c)
            if h == 'Upkd3d':
                k = re.fullmatch(r'u?int\d+_t\((0x[0-9a-f]+)u\)', vals[1][0])
                if not k or int(k.group(1), 16) >> 2 not in (0, 1):
                    raise Reject('vupkd3d128 type')
            self.vmx = True
            return ('r', 'lift::vmx::%s(%s)' % (h, ', '.join((['ctx'] if fl else []) + parts)), VEC)
        if name in VMX_BITS:
            if len(args) != 2:
                raise Reject(name + ' arguments')
            (a, at), (b, bt) = self.vrv(args[0]), self.vrv(args[1])
            self.vmx = True
            return ('r', '(%s %s %s)' % (self.as_vec(a, at), VMX_BITS[name], self.as_vec(b, bt)), VEC)
        if name in VMX_LOADS and len(args) == 2:
            # vmx128.sinc since 5 Dec: (the address's low 4 bits, the aligned 16 bytes holding EA), so Ghidra sees the
            # read and keeps the stores feeding it
            (lo, lt), (m, mt) = self.rv(args[0]), self.vrv(args[1])
            if lt.kind != 'int':
                raise Reject(name + ' of ' + lt.kind)
            self.vmx = True
            return ('r', 'lift::vmx::%sA(uint32_t(%s), %s)' % (VMX_LOADS[name], lo, self.as_vec(m, mt)), VEC)
        if name in VMX_LOADS or name == 'loadVectorForShiftLeft':
            code, t = self.rv(args[0])
            if t.kind not in ('int', 'ptr'):
                raise Reject(name + ' of ' + t.kind)
            self.vmx = True
            if name == 'loadVectorForShiftLeft':
                return ('r', 'lift::vmx::Lvsl(uint32_t(%s))' % code, VEC)
            return ('r', 'lift::vmx::%s(base, uint32_t(%s))' % (VMX_LOADS[name], code), VEC)
        if name in VMX_STORES:
            if len(args) != 2:
                raise Reject(name + ' arguments')
            (v, vt), (a, at) = self.vrv(args[0]), self.rv(args[1])
            if at.kind not in ('int', 'ptr'):
                raise Reject(name + ' address')
            self.vmx = True
            return ('r', 'lift::vmx::%s(base, %s, uint32_t(%s))' % (VMX_STORES[name], self.as_vec(v, vt), a), T('void'))
        if name == 'dataCacheBlockTouch':
            return ('r', '(void)0', T('void'))  # dcbt: no op (XenonRecomp emits nothing)
        if name == 'dataCacheBlockClearToZero':
            code, t = self.rv(args[-1])
            return ('r', 'lift::vmx::Dcbz(base, uint32_t(%s))' % code, T('void'))
        if name == 'trapWord':
            return ('r', '(void)0', T('void'))  # XenonRecomp doesn't trap either (twi 31,r0,22 marks the unreachable)
        if name in ('LZCOUNT', 'POPCOUNT'):
            code, t = self.rv(args[0])
            if t.kind != 'int':
                raise Reject(name + ' of ' + t.kind)
            if name == 'POPCOUNT':
                return ('r', 'int32_t(lift::Popcount(%s(%s)))' % (t.cpp(), code), I32)
            f = 'lift::Lzcount64' if t.size == 8 else 'lift::Lzcount32'
            if t.size < 4:
                raise Reject('LZCOUNT of a small type')
            return ('r', 'int32_t(%s(%s(%s)))' % (f, t.cpp(), code), I32)
        if name == 'ABS':
            code, t = self.rv(args[0])
            if t.kind == 'float':
                return ('r', '%s(__builtin_fabs(%s))' % (t.cpp(), code), t)
            return ('r', '%s(%s < 0 ? -%s : %s)' % (t.cpp(), code, code, code), t)
        if name == 'SQRT':
            code, t = self.rv(args[0])
            if SQRT_SINGLE and t.kind == 'float' and t.size == 4:
                # fsqrts: the root rounded to single (21 Dec: 82485808 kept it double, then 1 ULP off)
                return ('r', 'float(__builtin_sqrt(double(%s)))' % code, T('float', 4))
            return ('r', 'double(__builtin_sqrt(double(%s)))' % code, T('float', 8))
        return None

    def call(self, n, want, as_float=False):
        """a call: ('r', code, T); want = the type the result is assigned to, if it is"""
        b = self.builtin(n)
        if b is not None:
            return b
        self.calls = True
        target = self.ex(n.name)
        imp = None
        if target[0] == 'fn' and target[1] in self.imports:
            imp = self.imports[target[1]]
            how = '%s(ctx, base)' % imp
            ret = None
        elif target[0] == 'fn':
            if target[1] not in self.known:
                raise Reject('call to an import or non-function %X' % target[1])
            how = 'sub_%08X(ctx, base)' % target[1]
            ret = self.rets.get(target[1])
        elif target[0] == 'fptr':
            how = 'PPC_CALL_INDIRECT_FUNC(%s)' % target[1]
            ret = None
        else:
            raise Reject('call through ' + target[0])
        sets = []
        ri, fi = 3, 1
        if target[0] == 'fptr' and not (n.args and n.args.exprs):
            # A call through an object's table that Ghidra wrote without arguments, (**(code **)(*obj + 8))(): it
            # drops the object itself (r3, which the original sets up: 82261440's release of a member). Passed here;
            # as with everything lifted, the check judges it. Only for an object expression without effects.
            obj = self.vtable_object(n.name)
            if obj is not None:
                code, t = self.rv(obj)
                sets.append(reg_write('r', 3, t, code))
                ri = 4
        sig = self.sigs.get(target[1]) if target[0] == 'fn' and not imp else None
        if target[0] == 'fptr' and getattr(self, 'vecsets', None) and getattr(self, 'overridden', False) and n.args:
            # an indirect call whose override has vector arguments (callsites.py --vectors, vec_conventions.py): they
            # come first in the call, in the registers of the function's vector call sites, ascending (8 Dec). Only
            # when its vector sites all use one set; a call with fewer arguments than that set has none.
            if len(self.vecsets) > 1:
                # several sets: the n-th indirect call in the C is taken as the n-th call site by address (9 Dec:
                # 8265DC68, the wheel geometry); a mismatch shows in the check
                if not VEC_BY_ORDER or self.icall_n >= len(self.vecsites):
                    raise Reject('indirect calls with different vector argument sets')
                vs = sorted(self.vecsites[self.icall_n])
            else:
                vs = sorted(next(iter(self.vecsets)))
            exprs = n.args.exprs
            vecs = []
            if len(exprs) >= len(vs):
                try:
                    vecs = [self.vrv(exprs[k]) for k in range(len(vs))]
                except Reject:
                    vecs = []
            if vecs:
                sig = ['vs%d:16' % (x + 32) if x < 32 else 'v%d:16' % x for x in vs] + [None] * (len(exprs) - len(vs))
        if target[0] == 'fptr':
            self.icall_n += 1
        stack_passed = set()
        for i, arg in enumerate(n.args.exprs if n.args else []):
            vp = re.fullmatch(r'(?:vs(\d+)|v(\d+)):16', sig[i]) if sig and i < len(sig) and sig[i] else None
            if vp:
                # a vector argument: into the VMX register the callee reads it from
                vn = int(vp.group(1)) - 32 if vp.group(1) else int(vp.group(2))
                vc, vt = self.vrv(arg)
                sets.append('lift::VSet(ctx.v%d.u8, %s);' % (vn, self.as_vec(vc, vt)))
                self.vmx = True
                continue
            v = self.ex(arg)
            if v[0] == 'fn':
                code, t = '0x%08Xu' % v[1], U32
            else:
                code, t = self.rv(arg)
                pm = (re.fullmatch(r'_(\d+)_4_', arg.field.name) if NARROW_ARGS and isinstance(arg, c_ast.StructRef)
                      and arg.type == '.' and t.kind == 'int' and t.size == 4 else None)
                if pm and int(pm.group(1)) % 8 == 4:
                    # local_70._4_4_ as an argument: the low word of 8 bytes in memory, which the original loads whole
                    # (ld r3,112(r1): 82572AF8 passes a matrix's lanes in pairs to 825370F0, 8 Dec)
                    e = self.ex(arg.name)
                    if e[0] == 'mem':
                        code, t = 'lift::Load<uint64_t>(base, uint32_t(%s + %d))' % (e[1], int(pm.group(1)) - 4), T('int', 8, False)
                if pm and t.size == 8:
                    pass
                elif NARROW_ARGS and isinstance(arg, c_ast.ID) and arg.name in self.wide and t.kind == 'int' and t.size == 4:
                    # a parameter passed on unchanged: the original passes the whole register (mr keeps 64 bits;
                    # a narrowing would be an extsw/clrldi, which Ghidra shows as a cast). 821E79B8 passed six
                    # registers of two floats each on to 821E7498 sign-extended from their low halves (8 Dec)
                    code, t = self.wide[arg.name], T('int', 8, False)
                elif NARROW_ARGS and isinstance(arg, c_ast.Cast) and t.kind == 'int' and t.size == 4:
                    # (int)*param_r4 of an 8-byte value: Ghidra narrows it to the callee's int parameter, but the
                    # original passes the whole register (ld r5,0(r31): 82572AF8 passes a matrix as six 64-bit
                    # registers of two floats each to 821E79B8, which got their low halves only, 8 Dec)
                    ic, it = self.rv(arg.expr)
                    if it.kind == 'int' and it.size == 8:
                        code, t = ic, it
            m = REG.match(sig[i]) if sig and i < len(sig) and sig[i] else None
            sl = re.fullmatch(r'uint32_t\(sp \+ (-?\d+)\)', v[1]) if self.pairs and v[0] == 'mem' and t.size == 4 else None
            if sl and int(sl.group(1)) % 8 == 4:
                # a structure passed by value: the original loads each register whole (ld r5,96(r1)) and Ghidra's C has
                # the low word only (21 Dec: 82573038 and 82574808 pass a matrix so; the callee got half of it)
                reg = m.group(1) + m.group(2) if m else 'r%d' % ri
                at = int(sl.group(1)) - 4
                if at + self.frame in self.pairs.get((target[1] if target[0] == 'fn' else 'indirect', reg), ()):
                    code, t = 'lift::Load<uint64_t>(base, uint32_t(sp + %d))' % at, T('int', 8, False)
            sm = re.fullmatch(r'Stack\[(0x[0-9a-fA-F]+)\]:4', sig[i]) if sig and i < len(sig) and sig[i] else None
            if sm and t.kind in ('int', 'ptr', 'bool'):
                # a stack argument: into the outgoing slot of this function's frame, which the callee finds above its
                # entry r1 (the frame the call is made with: ctx.r1 = sp - frame)
                off = int(sm.group(1), 16)
                sets.append('lift::Store<uint32_t>(base, uint32_t(sp - %d + %d), uint32_t(%s));' % (self.frame, off, code))
                stack_passed.add('s%d' % off)
                continue
            if m:  # where the callee reads it
                sets.append(reg_write(m.group(1), int(m.group(2)), t, code))
                # arguments past what the callee's signature lists go in the registers after these
                if m.group(1) == 'r':
                    ri = max(ri, int(m.group(2)) + 1)
                else:
                    fi = max(fi, int(m.group(2)) + 1)
            elif t.kind == 'float':
                if fi > 13:
                    raise Reject('too many float arguments')
                sets.append(reg_write('f', fi, t, code))
                fi += 1
            else:
                if ri > 10:
                    raise Reject('too many arguments')
                sets.append(reg_write('r', ri, t, code))
                ri += 1
        # what the original passes: registers it sets up before the call that the callee reads (livein.py); Ghidra's
        # C must pass them all (it dropped 82297C38's third and fourth, and 824EBB68's this)
        key = imp or (target[1] if target[0] == 'fn' else 'indirect')
        if imp:
            reads = {'r3'}  # the critical section (FOLLOWED_IMPORTS)
        elif key != 'indirect':
            reads = set(self.livein.get('%08X' % key, ['r%d' % i for i in range(3, 11)] + ['f%d' % i for i in range(1, 14)]))
        else:
            reads = {'r%d' % i for i in range(3, 11)} | {'f%d' % i for i in range(1, 14)} | {'v%d' % i for i in range(128)}
        passed = set(re.findall(r'ctx\.([rfv]\d+)\.', ' '.join(sets)))
        if key == 'indirect' and getattr(self, 'overridden', False):
            # every indirect call here has its call-site signature in Ghidra (callsites.py, ApplyCallOverridesFm2):
            # each passes what the original sets up for that call. call_setup merges all of a function's indirect
            # calls into one, which a call with fewer arguments would "drop" from another.
            # (integer and, since the float sites were applied (2,811, 3 Dec), float arguments come from the
            # overrides; the check kept on floats "dropped" 82673CB0's f1, 7 Dec. Vector calls have no override.)
            reads = {r for r in reads if r[0] == 'v'} if not getattr(self, 'vecsets', None) else set()
        dropped = (self.setup.get(key, set()) & reads) - passed
        stack = sorted(r for r in self.setup.get(key, set()) if r[0] == 's' and r not in stack_passed)
        if stack:
            raise Reject('call drops a stack argument the original passes: %s to %s' % (
                ' '.join(stack), key if isinstance(key, str) else '%08X' % key))
        if dropped:
            raise Reject('call drops an argument the original passes: %s to %s' % (
                ' '.join(sorted(dropped, key=lambda r: (r[0], int(r[1:])))), key if isinstance(key, str) else '%08X' % key))
        # an argument Ghidra typed 32-bit computed from a 64-bit constant: the upper half is lost (825D0100 built a
        # 64-bit register mask from 0x8000000000000000 and passed it as an int; its checks passed, and every car's
        # shadow was drawn as a white glow, 1 Dec, bisect.py raceshot)
        for st in sets:
            m = re.match(r'ctx\.r\d+\.u64 = uint64_t\(int64_t\(int32_t\((.*)\)\)\);$', st)
            if m and re.search(r'0x[0-9a-fA-F]{9,}', m.group(1)):
                raise Reject('a 64-bit value passed as a 32-bit argument')
        frame_in = 'ctx.r1.u32 = uint32_t(sp - %d); ' % self.frame if self.frame else ''
        frame_out = ' ctx.r1.u32 = sp;' if self.frame else ''
        body = '%s %s%s;%s' % (' '.join(sets), frame_in, how, frame_out)
        rt, cls = None, 'r'
        if ret and VEC_RET.match(ret[0]):
            # a vector result (ApplyVecRetFm2): v1 after the call
            vm = VEC_RET.match(ret[0])
            self.vmx = True
            return ('r', '({ %s lift::VGet(ctx.v%d); })' % (body, vreg(vm)), VEC)
        if want is not None and want.kind == 'vec':
            raise Reject('vector result of a call')
        if ret and ret[0] != '<VOID>':
            m = REG.match(ret[0])
            if not m:
                raise Reject('callee return in ' + ret[0])
            cls = m.group(1)
            rt = T('float', 8) if as_float and cls == 'f' else parse_type(ret[1])
            if rt is None or not rt.scalar():
                rt = T('float', int(m.group(3))) if cls == 'f' else T('int', int(m.group(3)), False)
            if as_float and cls == 'r' and self.f1only:
                # Ghidra has the callee return an int, but this function only ever reads its calls' f1 (821F8E98,
                # 21 Dec: fmr f3,f1 after 821F8AA8, whose r3 is a leftover pointer; 64 of 64 calls wrong)
                cls, rt = 'f', T('float', 8)
        elif want is not None:
            rt = want
            # an untyped (undefinedN) result where the original only ever reads a call's f1 (8247B9D0: a double from
            # an indirect call, stored with stfd): the float register's bits
            cls = 'f' if want.kind == 'float' or (want.kind == 'int' and want.raw and want.size == 8 and self.f1only) else 'r'
        if rt is None:
            return ('r', '({ %s })' % body, T('void'))
        return ('r', '({ %s %s; })' % (body, reg_read(cls, 1 if cls == 'f' else 3, rt)), rt)

    @staticmethod
    def vtable_object(target):
        """obj in a call target of the form *(code **)(*obj + k) (any casts between), or None"""
        e = target
        while isinstance(e, c_ast.UnaryOp) and e.op == '*' and not (isinstance(e.expr, c_ast.Cast) and Lifter.is_code_pp(e.expr)):
            e = e.expr
        if not (isinstance(e, c_ast.UnaryOp) and e.op == '*'):
            return None
        e = e.expr.expr  # inside the (code **) cast
        while isinstance(e, c_ast.Cast):
            e = e.expr
        if isinstance(e, c_ast.BinaryOp) and e.op == '+' and isinstance(e.right, c_ast.Constant):
            e = e.left
            while isinstance(e, c_ast.Cast):
                e = e.expr
        if not (isinstance(e, c_ast.UnaryOp) and e.op == '*'):
            return None
        obj = e.expr

        class Effects(c_ast.NodeVisitor):
            found = False

            def visit_FuncCall(s, x):
                s.found = True

            def visit_Assignment(s, x):
                s.found = True

            def visit_UnaryOp(s, x):
                if x.op in ('++', '--', 'p++', 'p--'):
                    s.found = True
                s.generic_visit(x)
        fx = Effects()
        fx.visit(obj)
        return None if fx.found else obj

    @staticmethod
    def is_code_pp(cast):
        t = cast.to_type.type
        depth = 0
        while isinstance(t, c_ast.PtrDecl):
            depth += 1
            t = t.type
        return depth == 2 and isinstance(t, c_ast.TypeDecl) and getattr(t.type, 'names', None) == ['code']

    # ---- statements

    def st(self, n, out, ind):
        p = '    ' * ind
        if isinstance(n, c_ast.Compound):
            for s in n.block_items or []:
                self.st(s, out, ind)
        elif isinstance(n, c_ast.Decl):
            raise Reject('declaration inside the body')
        elif isinstance(n, c_ast.Assignment):
            out.append(p + self.assign(n, True)[0] + ';')
        elif isinstance(n, c_ast.FuncCall):
            out.append(p + self.call(n, None)[1] + ';')
        elif isinstance(n, (c_ast.UnaryOp, c_ast.BinaryOp, c_ast.Cast, c_ast.ID, c_ast.ExprList, c_ast.TernaryOp)):
            self.void_ok = isinstance(n, (c_ast.Cast, c_ast.ExprList))  # a value thrown away
            try:
                out.append(p + '(void)(' + self.rv(n)[0] + ');')
            finally:
                self.void_ok = False
        elif isinstance(n, c_ast.Return):
            self.ret_stmt(n, out, p)
        elif isinstance(n, c_ast.If):
            cond = self.rv(n.cond)[0]
            known = const_cond(cond)
            if known is not None:
                # a clamp's fsel on a constant (-1.0 < 0.0): one side never runs, so as a branch it could never be
                # covered and the function never kept (21 Dec: 82665208, 82664CB0, 8265DC68)
                out.append(p + '{ // %s: always %s' % (cond, str(known).lower()))
                if known or n.iffalse:
                    self.st(n.iftrue if known else n.iffalse, out, ind + 1)
                out.append(p + '}')
                return
            if (self.fselonly and isinstance(n.cond, c_ast.BinaryOp) and n.cond.op == '<' and
                    isinstance(n.cond.right, c_ast.Constant) and n.cond.right.value == '0.0' and cond.endswith(' < 0.0)')):
                cond = '!%s >= 0.0)' % cond[:-len(' < 0.0)')]
            out.append(p + 'if (%s) {' % cond)
            out.append(p + '    ' + self.block())
            self.st(n.iftrue, out, ind + 1)
            out.append(p + '} else {')
            out.append(p + '    ' + self.block())
            if n.iffalse:
                self.st(n.iffalse, out, ind + 1)
            out.append(p + '}')
        elif isinstance(n, c_ast.While):
            out.append(p + 'while (%s) {' % self.rv(n.cond)[0])
            out.append(p + '    ' + self.block())
            self.st(n.stmt, out, ind + 1)
            out.append(p + '}')
        elif isinstance(n, c_ast.DoWhile):
            out.append(p + 'do {')
            self.st(n.stmt, out, ind + 1)
            out.append(p + '} while (%s);' % self.rv(n.cond)[0])
        elif isinstance(n, c_ast.For):
            init = self.rv(n.init)[0] if n.init and not isinstance(n.init, c_ast.DeclList) else ''
            if isinstance(n.init, c_ast.Assignment):
                init = self.assign(n.init, False)[0]
            cond = self.rv(n.cond)[0] if n.cond else ''
            nxt = (self.assign(n.next, False)[0] if isinstance(n.next, c_ast.Assignment) else self.rv(n.next)[0]) if n.next else ''
            out.append(p + 'for (%s; %s; %s) {' % (init, cond, nxt))
            out.append(p + '    ' + self.block())
            self.st(n.stmt, out, ind + 1)
            out.append(p + '}')
        elif isinstance(n, c_ast.Goto):
            out.append(p + 'goto %s;' % n.name)
        elif isinstance(n, c_ast.Label):
            out.append('%s:;' % n.name)
            out.append(p + self.block())
            self.st(n.stmt, out, ind)
        elif isinstance(n, c_ast.Break):
            out.append(p + 'break;')
        elif isinstance(n, c_ast.Continue):
            out.append(p + 'continue;')
        elif isinstance(n, c_ast.Switch):
            out.append(p + 'switch (%s) {' % self.rv(n.cond)[0])
            self.st(n.stmt, out, ind + 1)
            out.append(p + '}')
        elif isinstance(n, c_ast.Case):
            out.append(p + 'case %s:' % self.rv(n.expr)[0])
            out.append(p + '    ' + self.block())
            for s in n.stmts or []:
                self.st(s, out, ind + 1)
        elif isinstance(n, c_ast.Default):
            out.append(p + 'default:')
            out.append(p + '    ' + self.block())
            for s in n.stmts or []:
                self.st(s, out, ind + 1)
        elif isinstance(n, c_ast.EmptyStatement):
            pass
        else:
            raise Reject('statement ' + type(n).__name__)

    def block(self):
        """a branch's marker: a check records which ran, and lift.py keeps a function only once all have (lift.h)"""
        if self.nblocks >= 256:  # (64 until 8 Dec, 128 until 20 Dec: lift.h LiftStats::kCoverWords)
            raise Reject('more than 256 branches')
        self.nblocks += 1
        return 'LIFT_BLOCK(%d);' % (self.nblocks - 1)

    def ret_stmt(self, n, out, p):
        r = self.info['ret']
        if n.expr is None or r['storage'] == '<VOID>':
            if n.expr is not None:
                out.append(p + '(void)(%s);' % self.rv(n.expr)[0])
            out.append(p + 'return;')
            return
        vm = VEC_RET.match(r['storage'])
        if vm:
            if isinstance(n.expr, c_ast.FuncCall):
                code, t = self.call(n.expr, VEC)[1:]
            else:
                code, t = self.vrv(n.expr)
            out.append(p + 'lift::VSet(ctx.v%d.u8, %s); return;' % (vreg(vm), self.as_vec(code, t)))
            self.vmx = True
            return
        m = REG.match(r['storage'])
        if not m:
            raise Reject('return in ' + r['storage'])
        if isinstance(n.expr, c_ast.FuncCall):
            code, t = self.call(n.expr, self.rtype)[1:]
        else:
            code, t = self.rv(n.expr)
        out.append(p + reg_write(m.group(1), int(m.group(2)), self.rtype, '%s(%s)' % (self.rtype.cpp(), code)) + ' return;')

    def lift(self, fn):
        decl = fn.decl.type
        params = {p['name']: p for p in self.info['params']}
        locals_ = {l['name']: l for l in self.info['locals']}
        r = self.info['ret']
        if r['storage'] != '<VOID>':
            self.rtype = type_of(decl.type)
            if VEC_RET.match(r['storage']) and is_vec16(self.rtype):
                self.rtype = VEC
            elif not self.rtype.scalar():
                raise Reject('return type ' + self.rtype.kind)
        self.ret_kind = ('LiftReturn::None' if r['storage'] == '<VOID>' else 'LiftReturn::Vec' if VEC_RET.match(r['storage'])
                         else 'LiftReturn::Float' if r['storage'].startswith('f') else 'LiftReturn::Int')
        if (UNREAD_VOID and self.ret_kind == 'LiftReturn::Int' and RAW_LIVEOUT is not None
                and self.info['addr'].upper() in UNREAD_VOID
                and 'r3' not in RAW_LIVEOUT.get(self.info['addr'].upper(), [])):
            # an int return no direct caller reads (21 Dec: 826602A0 "returns" a later call's leftover r3, 6% of
            # 5.1M calls differed): checked as void, so its r3 is only counted (void_r3), and the keep's void-r3
            # rule keeps it only where no caller can read r3 (no reads after direct calls, address not held)
            self.ret_kind = 'LiftReturn::None'

        # which variables have their address taken (they live in guest memory, on the stack)
        class Addr(c_ast.NodeVisitor):
            def __init__(s):
                s.names = set()

            def visit_UnaryOp(s, u):
                if u.op == '&' and isinstance(u.expr, c_ast.ID):
                    s.names.add(u.expr.name)
                s.generic_visit(u)
        av = Addr()
        av.visit(fn.body)

        class Assigned(c_ast.NodeVisitor):
            def __init__(s):
                s.names = set()
                s.count = {}

            def visit_Assignment(s, a):
                if isinstance(a.lvalue, c_ast.ID):
                    s.names.add(a.lvalue.name)
                    s.count[a.lvalue.name] = s.count.get(a.lvalue.name, 0) + 1
                s.generic_visit(a)

            def visit_UnaryOp(s, u):
                if u.op in ('++', '--', 'p++', 'p--') and isinstance(u.expr, c_ast.ID):
                    s.names.add(u.expr.name)
                s.generic_visit(u)
        assigned = Assigned()
        assigned.visit(fn.body)
        self.assign_count = assigned.count

        head = []
        for p in (decl.args.params if decl.args else []):
            if isinstance(p, c_ast.EllipsisParam):
                raise Reject('varargs')
            if isinstance(p, c_ast.Typename):  # (void)
                continue
            t = type_of(p.type)
            info = params.get(p.name)
            if not info:
                raise Reject('parameter without storage')
            vp = re.fullmatch(r'(?:vs(\d+)|v(\d+)):16', info['storage'])
            if vp and is_vec16(t):
                # a vector argument (ghidra/ApplyVecParamsFm2): Ghidra's vsN is VMX register N - 32, its vN register N
                n = int(vp.group(1)) - 32 if vp.group(1) else int(vp.group(2))
                self.vars[p.name] = (VEC, 'host', 0)
                head.append('    lift::V128 v_%s = lift::VGet(ctx.v%d);' % (p.name, n))
                self.vmx = True
                continue
            m = REG.match(info['storage'])
            sm = re.fullmatch(r'Stack\[(0x[0-9a-fA-F]+)\]:4', info['storage'])
            if sm and t.scalar() and t.kind != 'float' and t.bytes() == 4:
                # a stack argument (ghidra/ApplyStackParamsFm2): in the caller's frame, above this function's entry r1
                self.vars[p.name] = (t, 'host', 0)
                head.append('    %s v_%s = lift::Load<%s>(base, uint32_t(sp + %d));' % (t.cpp(), p.name, t.cpp(), int(sm.group(1), 16)))
                continue
            if not m:
                raise Reject('parameter in ' + info['storage'])
            if p.name in av.names:
                raise Reject('address of a parameter')
            self.vars[p.name] = (t, 'host', 0)
            if not t.scalar():
                raise Reject('parameter type ' + t.kind)
            head.append('    %s v_%s = %s;' % (t.cpp(), p.name, reg_read(m.group(1), int(m.group(2)), t)))
            if m.group(1) == 'r' and t.kind in ('int', 'ptr') and p.name not in assigned.names and int(m.group(2)) not in self.extended:
                head.append('    const uint64_t w_%s = ctx.r%s.u64; (void)w_%s;' % (p.name, m.group(2), p.name))
                self.wide[p.name] = 'w_' + p.name
        body = fn.body.block_items or []
        # A stack struct whose address goes somewhere: Ghidra's C stores the field it addresses and keeps the next one in
        # a variable (82508650 passes &local_10 and the callee reads local_c too). Once any stack local has its address
        # taken (or is an array), every stack local lives in guest memory, where the original keeps it.
        STK = re.compile(r'Stack\[(-?0x[0-9a-fA-F]+|-?\d+)\]')
        all_guest = os.environ.get('LIFT_STACK_ALL', '1') != '0' and any(
            isinstance(s, c_ast.Decl) and STK.match((locals_.get(s.name) or {}).get('storage', ''))
            and (s.name in av.names or type_of(s.type).kind == 'array') for s in body)
        stmts = []
        for s in body:
            if isinstance(s, c_ast.Decl):
                t = type_of(s.type)
                info = locals_.get(s.name)
                storage = info['storage'] if info else ''
                m = REG_INPUT.match(s.name)
                if m:
                    # a register Ghidra didn't see set up (garbage passed on, a callee's second result, a saved
                    # register): its value where it's used, which the lifted code's same calls leave the same
                    if not t.scalar():
                        raise Reject('register input type')
                    if s.name in assigned.names and m.group(1) == 'in':
                        # Ghidra reuses the register's variable as a local after assigning it (786 times in 297
                        # functions on 3 Dec): the register as the function found it, then an ordinary local
                        self.vars[s.name] = (t, 'host', 0)
                        head.append('    %s v_%s = %s;' % (t.cpp(), s.name, reg_read(m.group(2), int(m.group(3)), t)))
                        continue
                    self.vars[s.name] = (t, 'reg', (m.group(2), int(m.group(3))))
                    continue
                km = re.fullmatch(r'in_stack_([0-9a-f]{8})', s.name)
                if km and (t.scalar() or t.kind == 'array'):
                    # a stack slot read before this function writes it (Ghidra's in_stack_<offset from the entry r1>):
                    # memory, read where it's used, as the original reads it (a caller's stack argument the callee's
                    # signature now has, which this caller doesn't store, among them)
                    off = int(km.group(1), 16)
                    off = off - (1 << 32) if off & 0x80000000 else off
                    self.vars[s.name] = (t, 'guest', off)
                    continue
                vm = re.fullmatch(r'in_(vs?)(\d+)', s.name)
                if vm and is_vec16(t):
                    # a vector register as the function found it: Ghidra's vsN is VMX register N - 32 (in_vs34 is
                    # v2), its vN (N >= 32) the VMX128 register N. Read at entry, before any call can change it.
                    n = int(vm.group(2)) - 32 if vm.group(1) == 'vs' else int(vm.group(2))
                    if not 0 <= n < 128:
                        raise Reject('vector register input ' + s.name)
                    self.vars[s.name] = (VEC, 'host', 0)
                    head.append('    lift::V128 v_%s = lift::VGet(ctx.v%d);' % (s.name, n))
                    self.vmx = True
                    continue
                if s.name.startswith(('in_', 'unaff_', 'extraout_')):
                    raise Reject('register input')
                if is_vec16(t) and re.fullmatch(r'vs?\d+:16|HASH:[0-9a-f]+:16', storage):
                    # (a HASH one: a temporary, 4 Dec: the vectors Ghidra builds from the floats an lvlx reads)
                    self.vars[s.name] = (VEC, 'host', 0)
                    head.append('    lift::V128 v_%s{};' % s.name)
                    self.vmx = True
                    continue
                if t.kind == 'array' or s.name in av.names or (all_guest and STK.match(storage)):
                    m = STK.match(storage)
                    if not m:
                        raise Reject('addressed local not on the stack')
                    self.vars[s.name] = (t, 'guest', int(m.group(1), 0))
                    self.addressed.add(s.name)
                elif STK.match(storage) and t.scalar() and s.name not in assigned.names and UNSET_STACK:
                    # a stack local the C never assigns (fStack_4: the 4th lane of a vector the original builds from
                    # three floats it stores below r1, read back with lvx: whatever an earlier call left there): read
                    # from guest memory where it's used, as the original reads it, not 0 (8 Dec: 82572F48, the
                    # physics step's matrix-vector helper, differed in that lane on 74% of its calls)
                    self.vars[s.name] = (t, 'guest', int(STK.match(storage).group(1), 0))
                else:
                    if not t.scalar():
                        raise Reject('local type ' + t.kind)
                    self.vars[s.name] = (t, 'host', 0)
                    head.append('    %s v_%s{};' % (t.cpp(), s.name))
                if s.init:
                    raise Reject('initialised declaration')
            else:
                stmts.append(s)
        out = []
        for s in stmts:
            self.st(s, out, 1)
        if self.addressed and self.calls and os.environ.get('LIFT_STACK_CALLS') == '0':
            # a callee can write a local through its address, and Ghidra's C doesn't always allow for that (it folded
            # a local's constant through such a call in 826209B0, before it had the real parameters). Left to the check
            # since 2026-11-29; LIFT_STACK_CALLS=0 leaves these functions out again.
            raise Reject('stack locals and calls')
        if self.sums:
            out = self.render_sums(out)
        if True:
            # the recompiled code turns flush-to-zero on before each vector float instruction (lift_vmx.h does too)
            # and off before each scalar one: a scalar float statement turns it off first. In every function, not
            # only those with vector code: the mode is the thread's, and a caller's vector code leaves it on (20 Dec:
            # 82669840, no vector code, stored a denormal force as 0 on 18 calls; comparisons too: DAZ makes a
            # denormal equal 0)
            fixed = []
            for line in out:
                body = line.lstrip()
                if (SCALAR_FLOAT.search(line) and 'lift::vmx::' not in line
                        and body.startswith(('v_', 'lift::Store', '(', 'return', 'if (')) and not body.startswith('(void)')):
                    line = line[:len(line) - len(body)] + 'ctx.fpscr.disableFlushMode(); ' + body
                fixed.append(line)
            out = fixed
        lines = ['static void lifted_%s(PPCContext& __restrict ctx, uint8_t* base)' % self.info['addr'], '{',
                 '    const uint32_t sp = ctx.r1.u32; (void)sp;'] + head + out + ['}']
        return '\n'.join(lines)


# A branch no check ran can still be kept out of the way: if nothing the caller could see has happened before it (no
# store, no call, no register written; not in a loop, where an earlier pass could have), the lifted function returns
# there and the original runs the call from the start instead (LIFT_BAIL, src/decomp/lift.h). Guard clauses at the top
# of a function are the common case.
EFFECT = re.compile(r'lift::vmx::St|lift::vmx::Dcbz|lift::Store|\bsub_[0-9A-F]{8}\(ctx, base\)|\b__imp__\w+\(ctx, base\)|ctx\.[rf]\d+\.\w+ = |PPC_CALL_INDIRECT|\b(while|for|do)\b|goto ')


# Stores no caller sees, which the original's run from the start makes again: into this function's own frame (below its
# entry r1) and into the caller's r3-r10 save slots (sp+0x10..0x4F, which only the called function uses). Not the
# stack arguments above them, which the original then reads.
FRAME_STORE = re.compile(r'lift::Store<\w+>\(base, uint32_t\(sp \+ (?:-\d+|1[6-9]|[2-7]\d)\),')


# Calls into functions whose stores a logged copy can record (logged.cpp, written with the kept set): a bail after them
# puts back what they stored too (7 Dec). LOGGABLE: those functions; LOGGED_USED: the ones kept code calls.
LOGGABLE = set()
LOGGED_USED = set()
# LIFT_LOGGED_INDIRECT (default on since 7 Dec, keep 74i: 10,544 kept, every gate right; =0 turns it off): a kept function's own calls through pointers before a bail go to logged copies too; then
# every loggable virtual function that ran gets one (VIRTUALS)
LOGGED_INDIRECT = os.environ.get('LIFT_LOGGED_INDIRECT') != '0'
# LIFT_UNDO_ALL (default on): bails behind a loop or goto, with every store and call in the function logged (7 Dec)
UNDO_ALL = os.environ.get('LIFT_UNDO_ALL') != '0'
# LIFT_UNSET_STACK (default on, 8 Dec): stack locals the C never assigns are read from guest memory
UNSET_STACK = os.environ.get('LIFT_UNSET_STACK') != '0'
# LIFT_NARROW_ARGS (default on, 8 Dec): an argument Ghidra casts from 8 bytes to 4 is passed whole
NARROW_ARGS = os.environ.get('LIFT_NARROW_ARGS') != '0'
# LIFT_WIDE_VIEW (default on, 8 Dec): _local_N, a 16-byte view of a shorter stack array, is those 16 bytes in memory
WIDE_VIEW = os.environ.get('LIFT_WIDE_VIEW') != '0'
# LIFT_VEC_BY_ORDER (default on, 9 Dec): a function with indirect calls of different vector sets matches them by order
VEC_BY_ORDER = os.environ.get('LIFT_VEC_BY_ORDER') != '0'
# LIFT_VEC_BAIL (default on, 10 Dec): bails in functions with vector inputs when the vector registers are untouched
VEC_BAIL = os.environ.get('LIFT_VEC_BAIL') != '0'
# LIFT_VEC_SAVE (default on, 10 Dec): failing that, the bail saves and puts back v0-v13, v125-v127 (LiftVArgs)
VEC_SAVE = os.environ.get('LIFT_VEC_SAVE') != '0'
# LIFT_FROUND (default on, 11 Dec): (double)(longlong)x in a function with fctid+fcfid rounds to nearest
FROUND = os.environ.get('LIFT_FROUND') != '0'
# LIFT_FLOAT_BITS (default on, 11 Dec): (ulonglong)double under & | ^ is its bits
FLOAT_BITS = os.environ.get('LIFT_FLOAT_BITS') != '0'
VIRTUALS = set()
CALL = re.compile(r'\bsub_([0-9A-F]{8})\(ctx, base\)')


def vec_ok(code, pre):
    """a bail with vector inputs is safe when the vector registers are as at entry for the original's rerun: nothing
    before the bail sets one, and no call before it can change a volatile one the function reads (10 Dec: 8 substep
    functions were refused for any vector input)"""
    if 'VGet(ctx.v' not in code:
        return True
    if not VEC_BAIL or 'VSet(ctx.v' in pre:
        return False
    ins = {int(n) for n in re.findall(r'VGet\(ctx\.v(\d+)\)', code)}
    volatile = any(n < 14 or 32 <= n < 64 for n in ins)
    return not (volatile and re.search(r'\bsub_[0-9A-F]{8}\(ctx, base\)|PPC_CALL_INDIRECT|__imp__', pre))


VSAVED = set(range(14)) | {125, 126, 127}  # what LiftVArgs (lift.h) saves and puts back on a bail


def vec_save_ok(code):
    """the bail can put the vector registers back instead (LIFT_DIRECT bails + 8: LiftVArgs, 10 Dec): every vector
    register the function reads or sets is one LiftVArgs saves, and callees leave the others (v14-v31, v64-v124:
    non-volatile) as they were"""
    if not VEC_SAVE:
        return False
    regs = {int(n) for n in re.findall(r'V[GS]et\(ctx\.v(\d+)', code)}
    return regs <= VSAVED


def bail_unchecked(code, covered, nblocks, storeless=None):
    if nblocks > 256:
        raise Reject('not every branch ran')
    body = code[code.index('{'):]
    restore = undo = undo_all = vsave = False
    for i in range(nblocks):
        if covered >> i & 1:
            continue
        marker = 'LIFT_BLOCK(%d);' % i
        k = body.find(marker)
        pre = FRAME_STORE.sub('frame(', body[:k])
        vok = vec_ok(code, pre)
        if not vok and vec_save_ok(code):
            vok = vsave = True
        if k >= 0 and EFFECT.search(pre) and storeless is not None and vok:
            # calls before it into functions that store nothing outside their own frame (storeless_functions), with
            # the registers they and the argument setup change put back before the original runs (LIFT_DIRECT's
            # bails == 2, lift.h): the original's run from the start then sees what the lifted one did
            pre2 = re.sub(r'\bsub_([0-9A-F]{8})\(ctx, base\)', lambda m: 'pure()' if int(m.group(1), 16) in storeless else m.group(0), pre)
            pre2 = re.sub(r'ctx\.r(?:[0-9]|1[0-2])\.\w+ = |ctx\.f(?:[0-9]|1[0-3])\.\w+ = ', 'reg = ', pre2)
            if not EFFECT.search(pre2):
                body = body.replace(marker, 'LIFT_BAIL(%d);' % i, 1)
                restore = True
                continue
            # a loop before it or around it (where a later part of an earlier pass ran first): fine when the whole
            # function, past this branch too, has no effect but registers
            whole = re.sub(r'\bsub_([0-9A-F]{8})\(ctx, base\)', lambda m: 'pure()' if int(m.group(1), 16) in storeless else m.group(0), FRAME_STORE.sub('frame(', body))
            whole = re.sub(r'ctx\.r(?:[0-9]|1[0-2])\.\w+ = |ctx\.f(?:[0-9]|1[0-3])\.\w+ = ', 'reg = ', whole)
            if not EFFECT.search(re.sub(r'\b(while|for|do)\b', 'loop', whole)):
                body = body.replace(marker, 'LIFT_BAIL(%d);' % i, 1)
                restore = True
                continue
            # stores before it too: each store in the function then records what it overwrote (lift::UStore), and the
            # bail puts it back (LIFT_DIRECT bails == 3)
            # stores before it too: each store in the function then records what it overwrote (lift::UStore), and the
            # bail puts it back (LIFT_DIRECT bails == 3); so do the calls' (logged copies, LOGGABLE)
            pre3 = CALL.sub(lambda m: 'logged()' if int(m.group(1), 16) in LOGGABLE else m.group(0), pre2.replace('lift::Store', 'undo'))
            if LOGGED_INDIRECT:
                pre3 = pre3.replace('PPC_CALL_INDIRECT_FUNC(', 'logged(')
            if not EFFECT.search(pre3):
                body = body.replace(marker, 'LIFT_BAIL(%d);' % i, 1)
                restore = undo = True
                continue
            # a loop or goto before it or around it (7 Dec: the most common block left in the physics tree, 55 + 15):
            # code later in the text can then run before the bail, so the whole function logs its stores and calls
            # (undo_all), not only the text before the last bail
            whole3 = CALL.sub(lambda m: 'logged()' if int(m.group(1), 16) in LOGGABLE else m.group(0), whole.replace('lift::Store', 'undo'))
            if LOGGED_INDIRECT:
                whole3 = whole3.replace('PPC_CALL_INDIRECT_FUNC(', 'logged(')
            if UNDO_ALL and not EFFECT.search(re.sub(r'\b(while|for|do)\b', 'loop', whole3).replace('goto ', 'jump ')):
                body = body.replace(marker, 'LIFT_BAIL(%d);' % i, 1)
                restore = undo = undo_all = True
                continue
        if k < 0 or EFFECT.search(pre):
            # what blocks the bail, for the tally (reasons.tsv; counted as 'not every branch ran'): the first effect
            # the rules above couldn't excuse
            why = 'no marker' if k < 0 else 'vector registers' if not vok else None
            if why is None:
                rest = pre2 if storeless is not None else pre
                if storeless is not None:
                    rest = rest.replace('lift::Store', 'undo')
                    rest = CALL.sub(lambda m: 'logged()' if int(m.group(1), 16) in LOGGABLE else m.group(0), rest)
                    if LOGGED_INDIRECT:
                        rest = rest.replace('PPC_CALL_INDIRECT_FUNC(', 'logged(')
                m = EFFECT.search(rest)
                t = m.group(0) if m else ''
                why = ('call ' + t[4:12]) if t.startswith('sub_') else 'indirect call' if 'INDIRECT' in t else \
                    'import' if t.startswith('__imp__') else 'loop' if t in ('while', 'for', 'do') else 'goto' if t.startswith('goto') \
                    else 'vector store' if 'vmx' in t else 'store' if 'Store' in t else 'register' if t else 'loop around'
            raise Reject('not every branch ran: ' + why)
        body = body.replace(marker, 'LIFT_BAIL(%d);' % i, 1)
    if undo:
        # only the stores before the last bail: no loop or goto comes before a bail that needs the undo log (checked
        # above), so a store after it in the text never runs before one (logging every store cost round 67's kept
        # build 7.6% of its frame rate)
        cut = len(body) if undo_all else body.rindex('LIFT_BAIL(')
        def logged(m):
            a = int(m.group(1), 16)
            if a in LOGGABLE and (storeless is None or a not in storeless):
                LOGGED_USED.add(a)
                return 'logged_sub_%08X(ctx, base)' % a
            return m.group(0)
        pre = CALL.sub(logged, body[:cut].replace('lift::Store<', 'lift::UStore<').replace('lift::StoreV(', 'lift::UStoreV('))
        if LOGGED_INDIRECT and 'PPC_CALL_INDIRECT_FUNC(' in pre:
            # a call through a pointer before the bail: to the target's logged copy (a virtual function that ran,
            # write_logged), or it aborts
            pre = pre.replace('PPC_CALL_INDIRECT_FUNC(', 'LIFT_LOGGED_INDIRECT(')
            LOGGED_USED.add('indirect')
        body = pre + body[cut:]
        out = code[:code.index('{')] + body.replace('{', '{ // LIFT_BAIL_LOGGED' if 'logged_sub_' in body or 'LIFT_LOGGED_INDIRECT(' in body else '{ // LIFT_BAIL_UNDO', 1)
    else:
        out = code[:code.index('{')] + (body.replace('{', '{ // LIFT_BAIL_RESTORE', 1) if restore else body)
    return out.replace('{', '{ // LIFT_VSAVE', 1) if vsave and 'LIFT_BAIL(' in out else out


def stores_outside_frame(body):
    """whether a recompiled function may store outside its own frame: a store not through r1, an indirect call, an
    import (storeless(): a call to one that doesn't, and calls only such functions, can be made again)"""
    if re.search(r'__imp__(?!sub_)\w+\(ctx, base\)|PPC_CALL_INDIRECT', body):
        return True
    for op, args in re.findall(r'^\t// (\S+) ?(.*)$', body, re.M):
        if op in ('bctrl', 'bctr', 'sc') or (re.match(r'st|dcbz|dcbf', op) and not re.search(r'\(r1\)|^[^,]*,r1,', args)):
            return True
    return False


def outs_of(bits, rk):
    """LiftStats::outs: f1 (bit 8) too where callers read it and the function doesn't return a float (82574570: Ghidra's
    void, the original leaves a maximum in f1; unchecked, its callers drew more and the kept build ran 7% slower)"""
    f1, r3 = bits >> 31 & 1, bits >> 30 & 1
    bits &= 0x3FFFFFFF
    if f1 and rk != 'LiftReturn::Float':
        bits |= 1 << 8
    if r3 and rk == 'LiftReturn::Float':
        bits |= 1
    return bits


def storeless(calls, clean):
    ok = set(clean)
    changed = True
    while changed:
        changed = False
        for a in list(ok):
            if calls.get(a, set()) - ok:
                ok.discard(a)
                changed = True
    return ok


# ---- input --------------------------------------------------------------------------------------------------

HEADER = ''.join('typedef int %s;\n' % n for n in list(INT) + ['bool', 'code', 'float10', 'undefined3', 'undefined5',
                                                                'undefined6', 'undefined7', 'undefined16', 'vec128', 'uint3',
                                                                'int3', 'uint5', 'uint6', 'uint7'] if n not in ('char', 'short', 'int'))
QUALIFIED = re.compile(r'[A-Za-z_~][\w~]*(?:::[A-Za-z_~][\w~]*)+')


# Ghidra's warnings that don't make its C wrong: the register save/restore helpers it's told to treat as nothing
# (ghidra/ImportFm2Symbols.java), dead blocks dropped, switch tables we supplied, overlapping global names, and a
# tail jump through a pointer written as a call (which it is, then a return), and parameters we set ourselves
# (ghidra/ApplyParamsFm2.java, as custom storage).
# Lifted functions a check run can't survive (the game dies without a log line), found with bisect.py's boot test:
# 827FBCC8 only with the stack poisoned, even 0x100 bytes deep (30 Nov; its callees fill a buffer in its frame).
CHECK_CRASHES = {'827FBCC8'}
# Pass their checks but break a kept build (found with bisect.py): 8252E0F0 froze the AI race 13 s in (1 Dec,
# racefreeze; a loop over 4x3 calls, its checks raced with other threads, so they can't judge it)
# and 8252B4B0..8252C340 (8252BEB0 found, the 8 together clear it) made the AI race 10% faster than the original (1 Dec,
# bisect.py racefps 30:120: 10,200 frames against ~9,000): skipped work. Same module; some of their checks raced too.
KEPT_BAD = {'8252E0F0', '8252B4B0', '8252BB20', '8252BE28', '8252BEB0', '8252BF20', '8252BF68', '8252C330', '8252C340'}
# `buf[0] = buf;`: Ghidra's reading of MSVC std::string's "short string? use the inline buffer" choice. The original
# keeps the chosen pointer in a register; this writes it over the string's first 4 characters. Checks miss it when
# only non-matching names reach it: 824494A8 (CCompressedVolume::vf37, a _stricmp) passed 20 check runs, then hung
# the kept build at frame 38 (30 Nov, bisect.py racestart).
SELF_POINTER = re.compile(r'\b(\w+)\[0\]\s*=\s*(?:\([^()]*\)\s*)?\1\s*;')

HARMLESS = re.compile(r'replaced with injection: fm2_saverest|Removing unreachable block|Switch is manually overridden'
                      r'|overlap smaller symbols|Treating indirect jump as call|Could not recover jumptable'
                      r'|Unknown calling convention'
                      # Ghidra re-ran its analysis to keep stores to stack variables an alias might read (8 Dec: 57
                      # functions, 3 in the physics substep: 8265DC68 wheel geometry, 8265EDB8, 8265F...); the C is
                      # whole, and the checks judge it
                      r'|Restarted to delay deadcode elimination')


def sanitize(name):
    return re.sub(r'[^\w]', '_', name.replace('::~', '__dtor_').replace('::', '__'))


CONST_COND = re.compile(r'\(+lift::Load<(float|double)>\(base, 0x(8[0-9A-F]{7})u\)\)* (<|<=) 0\.0\)')
RDATA = (0x82000600, 0x82000600 + 0x18345C)  # the image's read-only data (out/tu4/image.sections)
IMAGE = None


def const_cond(code):
    """True or False for a rendered condition that compares a constant in the read-only data with 0.0, else None"""
    global IMAGE
    m = CONST_COND.fullmatch(code) if FOLD_CONST else None
    if not m or not RDATA[0] <= int(m.group(2), 16) < RDATA[1]:
        return None
    if IMAGE is None:
        IMAGE = open(os.path.join(ROOT, 'out', 'tu4', 'image.bin'), 'rb').read()
    v = struct.unpack_from('>f' if m.group(1) == 'float' else '>d', IMAGE, int(m.group(2), 16) - 0x82000000)[0]
    return v < 0 if m.group(3) == '<' else v <= 0


def cfix(f):
    """(C, LiftInfo entry) of a function: its corrected C (cfix/<address>.c next to this file, so a round's copy of the
    lifter has its own) or Ghidra's. A corrected file's local_<hex> variables are at entry r1 minus that"""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cfix', f['addr'] + '.c')
    if not CFIX or not os.path.exists(path):
        return f['c'], f
    c = open(path).read()
    stack = [{'name': n, 'type': '', 'size': 0, 'storage': 'Stack[-0x%x]:4' % int(h, 16)}
             for n, h in sorted(set(re.findall(r'\b(local_([0-9a-f]+))\b', c)))]
    # (its other undefined1 name [16] variables are vector registers, as Ghidra's auVar)
    stack += [{'name': n, 'type': '', 'size': 16, 'storage': 'HASH:0:16'}
              for n in sorted(set(re.findall(r'\bundefined1 (\w+) ?\[16\];', c))) if not n.startswith('local_')]
    return c, dict(f, c=c, locals=[l for l in f['locals'] if l['name'] not in {x['name'] for x in stack}] + stack)


def prepare(c, names_by_raw):
    """Ghidra's C -> (parseable C, sanitized name -> address for the qualified names it uses)"""
    c = re.sub(r'/\*.*?\*/', '', c, flags=re.S)
    found = {}

    def repl(m):
        s = sanitize(m.group(0))
        if m.group(0) in names_by_raw:
            found[s] = names_by_raw[m.group(0)]
        return s
    c = QUALIFIED.sub(repl, c)
    # Ghidra prints a negation of a negation as --x, which C reads as a decrement (20 Dec): 82665D18, the suspension
    # force, subtracted 1.0 in its bump-stop branch (if (--dVar9 < 0.0)), wrong on 13% of the aero route's calls; and
    # --(double)x didn't parse (8266A198). Ghidra writes no ++ or -- operators (none in 18,774 functions' C but these
    # five), so -- before an operand is always two minus signs
    c = re.sub(r'(?<![\w)\]])--(?=[\w(])', '- -', c)
    return c, found


def write_logged(out_dir, calls, ppc, hooked):
    """logged.h and logged_NNN.cpp: the recompiled bodies of the functions kept code calls before a bail
    (LOGGED_USED) and all they call, as logged_sub_X, each store recording what it overwrites first (LIFT_LOGGED_*,
    lift.h): a bail puts that back too. Stores into the stack below the lifted function aren't recorded."""
    used = {a for a in LOGGED_USED if a != 'indirect'}
    if 'indirect' in LOGGED_USED:
        used |= VIRTUALS & LOGGABLE
    need, todo = set(used), list(used)
    while todo:
        for c in calls.get(todo.pop(), ()):
            if c not in need:
                need.add(c)
                todo.append(c)
    bodies = {}
    for f in sorted(os.listdir(ppc)):
        if f.startswith('ppc_recomp.') and f.endswith('.cpp'):
            t = open(os.path.join(ppc, f), encoding='utf-8', errors='replace').read()
            for m in re.finditer(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\) \{(.*?)\n\}', t, re.S):
                if int(m.group(1), 16) in need:
                    bodies[int(m.group(1), 16)] = m.group(2)
    with open(os.path.join(out_dir, 'logged.h'), 'w') as h:
        h.write('// Logged copies of recompiled game functions (tools/decomp/lift.py write_logged): keep out of the repository.\n#pragma once\n')
        for a in sorted(bodies):
            h.write('void logged_sub_%08X(PPCContext& __restrict ctx, uint8_t* base);\n' % a)
    # what a logged copy can't undo aborts before it happens (LiftLoggedAbort: the lifted run counts as a bail): a hook
    # (the port's C++), an import, an atomic, MMIO, setjmp/longjmp; a call through a pointer goes to the target's
    # logged copy if there is one (logged_table.cpp)
    rename = [(re.compile(r'\bPPC_STORE_U(8|16|32|64)\('), r'LIFT_LOGGED_STORE_U\1('), (re.compile(r'\bPPC_GUEST_VSTORE\('), 'LIFT_LOGGED_VSTORE('),
              (re.compile(r'\bFM2_MEMSET\('), 'LIFT_LOGGED_MEMSET('), (re.compile(r'\bPPC_CALL_INDIRECT_FUNC\('), 'LIFT_LOGGED_INDIRECT('),
              (re.compile(r'\b__imp__(?!sub_)\w+\(ctx, base\)'), 'lift::LiftLoggedAbort()'),
              (CALL, lambda m: 'lift::LiftLoggedAbort()' if int(m.group(1), 16) in hooked else 'logged_sub_%s(ctx, base)' % m.group(1))]
    items, per = sorted(bodies.items()), 300
    for i in range(0, len(items), per):
        with open(os.path.join(out_dir, 'logged_%03d.cpp' % (i // per)), 'w') as out:
            out.write('// Logged copies of recompiled game functions (tools/decomp/lift.py write_logged): keep out of the repository.\n')
            out.write('#include "ppc_hooks.h" // (as the recompiled code has it, force-included)\n#include "decomp/lift.h"\n#include "ppc_recomp_shared.h"\n#include "logged.h"\n\n')
            out.write('#undef FM2_CAS\n#define FM2_CAS(p, e, d) (lift::LiftLoggedAbort(), false)\n#undef PPC_MM_STORE_U32\n'
                      '#define PPC_MM_STORE_U32(x, y) lift::LiftLoggedAbort()\n#undef FM2_SETJMP\n#define FM2_SETJMP(b) (lift::LiftLoggedAbort(), 0)\n'
                      '#undef FM2_LONGJMP\n#define FM2_LONGJMP(b, v) lift::LiftLoggedAbort()\n'
                      # the global interrupt lock (mtmsr): an abort after taking it would never release it (round 72's
                      # kept build hung at boot, 7 Dec)
                      '#undef PPC_MSR_CHANGED\n#define PPC_MSR_CHANGED(c, o) lift::LiftLoggedAbort()\n\n')
            for a, body in items[i:i + per]:
                for r, w in rename:
                    body = r.sub(w, body)
                out.write('void logged_sub_%08X(PPCContext& __restrict ctx, uint8_t* base) {%s\n}\n\n' % (a, body))
    with open(os.path.join(out_dir, 'logged_table.cpp'), 'w') as out:
        out.write('// Logged copies of recompiled game functions (tools/decomp/lift.py write_logged): keep out of the repository.\n')
        out.write('#include <algorithm>\n\n#include "decomp/lift.h"\n#include "ppc_recomp_shared.h"\n#include "logged.h"\n\n')
        out.write('namespace\n{\nstruct Entry\n{\n    uint32_t a;\n    PPCFunc* f;\n};\nconst Entry kLogged[] = {\n')
        for a in sorted(bodies):
            out.write('    { 0x%08X, logged_sub_%08X },\n' % (a, a))
        out.write('};\n}\n\nPPCFunc* lift::LiftLoggedLookup(uint32_t target)\n{\n'
                  '    const Entry* e = std::lower_bound(std::begin(kLogged), std::end(kLogged), target, [](const Entry& x, uint32_t t) { return x.a < t; });\n'
                  '    return e != std::end(kLogged) && e->a == target ? e->f : nullptr;\n}\n')
    print('logged copies: %d functions (%d called from kept code)' % (len(bodies), len(used)))


def main(argv):
    args = argv[1:]
    if not args:
        print(__doc__)
        return 1
    info_path = args.pop(0)
    keep = None
    partial = {}  # kept functions with branches no check ran: address -> the ones that did
    follow = True
    out_dir = os.environ.get('LIFT_OUT') or os.path.join(ROOT, 'out', 'lift')  # LIFT_OUT: elsewhere (a trial)
    while args:
        a = args.pop(0)
        if a == '--keep':
            # one check file or several (comma separated, say from different routes): kept if it never differed, (void
            # by Ghidra) left r3 as the original did, as callers may use it, and every branch ran in a passing check.
            # Calls a check couldn't judge (raced: another thread changed what the lifted run read; unchecked: it
            # reached an import or a hook) count neither way, so at least one call has to have been judged (and passed):
            # three functions without branches whose every call reached an import were kept unchecked, and crashed boot
            keep = {}
            failed, covered, branches, judged = set(), collections.Counter(), {}, collections.Counter()
            void_r3 = set()  # void by Ghidra, and r3 came back different from the original's
            # LIFT_STALE=<file>: addresses whose lifted code changed since some of these checks ran. With LIFT_STALE_IN
            # (comma-separated path prefixes: the older rounds' files) only those files' lines for them are ignored, so
            # checks of the new code still count; without it the addresses aren't kept at all (the 30 Nov use)
            stale = set(open(os.environ['LIFT_STALE']).read().split()) if os.environ.get('LIFT_STALE') else set()
            stale_in = [x for x in os.environ.get('LIFT_STALE_IN', '').split(',') if x]
            for path in args.pop(0).split(','):
                old = any(path.startswith(x) for x in stale_in)
                for line in open(path):
                    f = line.rstrip('\n').split('\t')
                    if f[0] == 'address' or int(f[1]) == 0:
                        continue
                    if old and f[0] in stale:
                        continue
                    if int(f[2]):
                        failed.add(f[0])
                    if int(f[3]):
                        void_r3.add(f[0])
                    keep[f[0]] = int(f[1])
                    judged[f[0]] += int(f[1]) - (int(f[8]) + int(f[9]) if len(f) > 9 else 0)
                    if len(f) > 6:
                        branches[f[0]] = int(f[5])
                        covered[f[0]] |= int(f[6], 16)
            if stale_in:
                stale = set()  # (handled per file above)
            # LIFT_RACY_OK=<file>: addresses whose every memory difference was at an address 5+ unrelated functions
            # differ at too (a counter other threads tick: 829FFF2B, off by one), so judged a race: differing doesn't
            # drop them. Trial 7 Dec (the 22 physics ones, keep 74r: +8 kept): racefps BAD 3 times (15,400 frames from 30 to
            # 120 s against ~8,300: skipped work) in sets with 824BCBC0 824F2510 82521628 82577090, then ok twice with
            # all four: some go wrong only sometimes, so these differences were not all races. Off by default; not used
            racy_ok = set(open(os.environ['LIFT_RACY_OK']).read().split()) if os.environ.get('LIFT_RACY_OK') else set()
            failed -= racy_ok
            for a in list(keep):
                if a in failed or judged[a] <= 0 or a in stale:
                    del keep[a]
                elif covered[a] != (1 << branches.get(a, 0)) - 1:
                    # some branches never ran in a check: kept only if each is reached before anything the caller
                    # could see (bail_safe, below), and turned into a hand-back to the original (LIFT_BAIL)
                    partial[a] = covered[a]
        elif a == '--strict':
            follow = False
        elif a == '--out':
            out_dir = args.pop(0)

    symbols = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'symbols.json')))
    livein = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'livein.json')))  # livein.py
    # vector registers (livein.py --vectors): a callee's vector arguments join its registers, so a call the lifter
    # makes without them "drops an argument"; a function whose callers read a volatile vector register it writes
    # (v0-v13, v32-v63: a vector result) isn't lifted
    vpath = os.path.join(ROOT, 'out', 'decomp', 'vlivein.json')
    vresult = set()
    if os.path.exists(vpath):
        for a, vs in json.load(open(vpath)).items():
            livein[a] = livein.get(a, ['r%d' % i for i in range(3, 11)] + ['f%d' % i for i in range(1, 14)]) + vs
        vout = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'vliveout.json')))
        vwr = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'vwrites.json')))
        volatile = {'v%d' % i for i in list(range(0, 14)) + list(range(32, 64))}
        vresult = {a for a in vout if set(vout[a]) & set(vwr.get(a, [])) & volatile}
    # the registers besides r3 and f1 that callers read after each function returns (livein.py), for the check to
    # compare: bits r3-r10 0-7, f1-f13 8-20, as LiftStats::outs
    liveout = {}
    global RAW_LIVEOUT
    RAW_LIVEOUT = {k.upper(): v for k, v in json.load(open(os.path.join(ROOT, 'out', 'decomp', 'liveout.json'))).items()}
    for a, regs in json.load(open(os.path.join(ROOT, 'out', 'decomp', 'liveout.json'))).items():
        bits = 0
        for r in regs:
            n = int(r[1:])
            if r[0] == 'r' and 4 <= n <= 10:
                bits |= 1 << (n - 3)
            elif r[0] == 'f' and 2 <= n <= 13:
                bits |= 1 << (8 + n - 1)
            elif r == 'f1':
                bits |= 1 << 31  # f1: compared where the function doesn't return a float (outs_of)
            elif r == 'r3':
                bits |= 1 << 30  # r3: compared where it returns a float (outs_of; void ones: void_r3)
        liveout[int(a, 16)] = bits
    img = open(os.path.join(ROOT, 'out', 'tu4', 'image.bin'), 'rb').read()
    funcs = [json.loads(l) for l in open(info_path, encoding='utf-8')]
    if keep is not None and void_r3:
        # A function Ghidra calls void that left r3 different: that fails it only where a caller could read r3. It
        # can't if no direct caller's own code reads r3 after the call (liveout.json, tail calls followed) and nothing
        # holds the function's address (a word of the image, or an address built in code: xrefs.json), so no call
        # through a pointer reaches it. The scan is generous: any aligned word that equals the address counts.
        raw_liveout = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'liveout.json')))
        xrefs = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'xrefs.json')))
        want = {int(a, 16) for a in void_r3}
        held = {w for (w,) in struct.iter_unpack('>I', img[:len(img) & ~3]) if w in want}
        for x in xrefs.values():
            held |= {int(d, 16) for d in x.get('data', [])} & want
        called = set()
        for x in xrefs.values():
            called |= {int(c, 16) for c in x.get('calls', [])} & want
        spared = 0
        for a in void_r3:
            n = int(a, 16)
            if a in keep and a not in failed and 'r3' not in raw_liveout.get(a, []) and n not in held and n in called:
                spared += 1
            else:
                keep.pop(a, None)
                partial.pop(a, None)
        print('void functions whose r3 differed: %d, kept where no caller can read it: %d' % (len(void_r3), spared))

    # names Ghidra prints for functions: FUN_xxxxxxxx, and the symbol names (unique ones only)
    count = collections.Counter(s['name'] for s in symbols.values())
    names_by_raw = {s['name']: int(a, 16) for a, s in symbols.items() if count[s['name']] == 1}
    ambiguous = collections.defaultdict(list)  # sanitized name several functions share -> their addresses
    for a, sy in symbols.items():
        if count[sy['name']] > 1:
            ambiguous[sanitize(sy['name'])].append(int(a, 16))
    rets = {int(f['addr'], 16): (f['ret']['storage'], f['ret']['type'], f['ret']['size']) for f in funcs if 'ret' in f}
    sigs = {int(f['addr'], 16): [p['storage'] for p in f['params']] for f in funcs if 'params' in f}

    # functions not to lift: those the port already replaces, and those with stores the check can't see
    taken = set()  # replaced in src/decomp (they run their originals inside a check)
    for d, _, files in os.walk(os.path.join(ROOT, 'src')):
        for f in files:
            if f.endswith('.cpp'):
                t = open(os.path.join(d, f), encoding='utf-8', errors='replace').read()
                taken |= {int(a, 16) for a in re.findall(r'TU_SUB\(([0-9A-F]{8})\)', t)}
    hooked = set()  # replaced by the port's own C++ (their stores aren't logged)
    passthrough = set()  # hooks that run their original inside a check (FM2_SHADOW_ORIGINAL): checks follow them
    for d in tu_build_dirs('remapped'):
        for dd, _, files in os.walk(os.path.join(ROOT, d)):
            for f in files:
                if f.endswith('.cpp'):
                    t = open(os.path.join(dd, f), encoding='utf-8', errors='replace').read()
                    hooked |= {int(a, 16) for a in re.findall(r'PPC_FUNC\(sub_([0-9A-F]{8})\)', t)}
                    passthrough |= {int(a, 16) for a in re.findall(r'PPC_FUNC\(sub_([0-9A-F]{8})\)\s*\{\s*FM2_SHADOW_ORIGINAL', t)}
    for d in tu_build_dirs('generated'):
        for dd, _, files in os.walk(os.path.join(ROOT, d)):
            for f in files:
                if f.endswith('.cpp'):
                    t = open(os.path.join(dd, f), encoding='utf-8', errors='replace').read()
                    taken |= {int(a, 16) for a in re.findall(r'PPC_FUNC\(sub_([0-9A-F]{8})\)', t)}
    taken |= hooked
    # A check runs the lifted version against an overlay, so everything it calls has to keep to loads and stores
    # that go through it (tools/patch_mem.py routes the vector and block ones there, and setjmp/longjmp, which may
    # only jump within the run), and no hooks (the port's C++). Imports and calls through pointers are caught as they happen (the run is abandoned and
    # the function isn't kept); --strict leaves out functions that reach them at all.
    calls, impure, setups, extended = {}, set(), {}, {}
    fused = set()  # functions with single-precision multiply-adds (Lifter.fused)
    fround = set()  # functions with fctid then fcfid: a rounding to nearest (Lifter.fround)
    fchains = {}  # their fmuls/fmadds chains (float_chains)
    convs = {}  # (has fcfid, has fctiw/fctid) per function
    pairs = {}  # argument registers loaded whole from the frame (stack_pairs)
    fselonly = set()  # functions whose float comparisons are all fsels (FSEL_NAN)
    mulint = set()  # functions converting only fmuls results to int (rounded_products)
    frame_only = set()  # functions that store only into their own frame (stores_outside_frame)
    nolog = set()  # functions a logged copy can't record (LOGGABLE)
    f1only = set()  # functions whose calls' results are read from f1 only (results_after_calls)
    ppc = ppc_tu4(ROOT)
    for f in os.listdir(ppc):
        if f.startswith('ppc_recomp.') and f.endswith('.cpp'):
            t = open(os.path.join(ppc, f), encoding='utf-8', errors='replace').read()
            for m in re.finditer(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\) \{(.*?)\n\}', t, re.S):
                a, body = int(m.group(1), 16), m.group(2)
                calls[a] = {int(c, 16) for c in re.findall(r'\bsub_([0-9A-F]{8})\(ctx, base\)', body)}
                if not stores_outside_frame(body):
                    frame_only.add(a)
                # (what a logged copy can't do: write guest memory outside the store macros, or change a callee-saved
                # vector register, which an abort can't put back; imports, hooks, atomics and calls through pointers
                # abort at run time instead, write_logged)
                if re.search(r'memcpy\(|memset\(|simde_mm_store\w*\(\(\w+\*\)\(base|__savevmx|ctx\.v(?:1[4-9]|2\d|3[01]|6[4-9]|[7-9]\d|1[01]\d|12[0-7])\.', body):
                    nolog.add(a)
                setups[a] = call_setup(body)
                pairs[a] = stack_pairs(body) if STACK_PAIRS else {}
                if re.search(r'// fn?m(?:add|sub)s ', body):
                    fused.add(a)
                    fchains[a] = float_chains(body)
                # registers the original sign- or zero-extends from 32 bits: where Ghidra's C casts one of those to
                # 64 bits, the cast is that extension (8263E068's extsw), not a read of the register's top half
                extended[a] = {int(r) for r in re.findall(r'// (?:extsw|clrldi|rldicl) r\d+,r(\d+)', body)}
                # which int <-> float conversions the original has at all: without fcfid an int-to-float cast in
                # Ghidra's C is a reinterpretation, without fctiw/fctid a float-to-int one (82675618: stfs of a float
                # through Ghidra's uint *, printed param_r3[3] = (uint)fVar1)
                convs[a] = (len(re.findall(r'// fcfid', body)), len(re.findall(r'// fcti', body)))
                if INT_ROUND and rounded_products(body):
                    mulint.add(a)
                if FSEL_NAN and re.search(r'// fsel', body) and not re.search(r'// fcmp', body):
                    fselonly.add(a)
                if FROUND and re.search(r'// fctid (f\d+),f\d+\n(?:.*\n){0,4}?\s*// fcfid f\d+,\1\b', body):
                    fround.add(a)
                after = results_after_calls(body)
                if 'f1' in after and 'r3' not in after:
                    f1only.add(a)
                follows = not follow and re.search(r'PPC_CALL_INDIRECT_FUNC|\b__imp__(?!sub_)\w+\(ctx, base\)', body)
                # (vector stores, lwarx/stwcx. and dcbz go through the overlay too: tools/patch_mem.py)
                if re.search(r'setjmp|longjmp|simde_mm_store\w*\(\(\w+\*\)\(base|[^_]memset\(base|memcpy\(base', body) or (a in hooked and a not in passthrough) or follows:
                    impure.add(a)
    changed = True
    while changed:
        changed = False
        for a, cs in calls.items():
            if a not in impure and cs & impure:
                impure.add(a)
                changed = True
    unlogged = impure
    rerunnable = storeless(calls, frame_only - impure - set(hooked))
    # functions a logged copy can stand in for (nolog), calling only such functions (LIFT_LOGGED=0: none)
    if os.environ.get('LIFT_LOGGED', '1') != '0':
        ok = {a for a in calls if a not in nolog}
        changed = True
        while changed:
            changed = False
            for a in list(ok):
                if calls[a] - ok:
                    ok.discard(a)
                    changed = True
        LOGGABLE.update(ok)

    mapping = open(os.path.join(ppc, 'ppc_func_mapping.cpp')).read()
    known = {int(a, 16) for a in re.findall(r'\{ 0x([0-9A-F]+), sub_', mapping)}
    imports = {int(a, 16): n for a, n in re.findall(r'\{ 0x([0-9A-F]+), (__imp__(?!sub_)\w+) \}', mapping) if n in FOLLOWED_IMPORTS}
    import_stubs = {int(a, 16) for a in re.findall(r'\{ 0x([0-9A-F]+), __imp__(?!sub_)\w+ \}', mapping)}
    # functions whose every indirect call has a call-site signature override (callsites.txt, applied in Ghidra)
    overridden = set()
    vecsets = collections.defaultdict(set)  # function -> the vector register sets of its indirect calls (8 Dec)
    vecsites = {}  # function -> each indirect call site's vector registers, in address order (9 Dec)
    cs_path = os.path.join(ROOT, 'out', 'decomp', 'callsites.txt')
    if os.path.exists(cs_path):
        sites = collections.defaultdict(set)
        for l in open(cs_path):
            p = l.split()
            if len(p) >= 3:
                sites[p[0]].add(int(p[1], 16))
        site_regs = collections.defaultdict(dict)
        for l in open(cs_path):
            p = l.split()
            v = tuple(int(t[1:]) for t in p[2:] if t.startswith('v'))
            if v:
                vecsets[p[0]].add(v)
            if len(p) >= 3:
                site_regs[p[0]][int(p[1], 16)] = v
        for a, d in site_regs.items():
            vecsites[a] = [d[k] for k in sorted(d)]
        for a, ss in sites.items():
            if a in symbols:
                st, size = int(a, 16), symbols[a]['size']
                bctrl = {st + i for i in range(0, size, 4) if struct.unpack_from('>I', img, st + i - IMAGE_BASE)[0] == 0x4E800421}
                if bctrl and bctrl <= ss:
                    overridden.add(a)
    parser = c_parser.CParser()
    reasons = collections.Counter()
    why = {}
    done = []
    trace = open(os.environ['LIFT_TRACE'], 'w') if os.environ.get('LIFT_TRACE') else None  # the function being lifted
    for f in funcs:
        addr = int(f['addr'], 16)
        if trace:
            trace.write(f['addr'] + '\n')
            trace.flush()
        if keep is not None and f['addr'] not in keep:
            continue
        try:
            if 'error' in f:
                raise Reject('decompile failed')
            if addr in taken:
                raise Reject('already replaced')
            if addr in unlogged:
                raise Reject('hooks in its calls')
            if f['addr'] in CHECK_CRASHES:
                raise Reject('crashes a check run')
            if f['addr'] in KEPT_BAD:
                raise Reject('breaks a kept build (KEPT_BAD)')
            if f['addr'] in vresult and not VEC_RET.match(f.get('ret', {}).get('storage', '')):
                raise Reject('vector result')
            if any('%08X' % c in vresult and not VEC_RET.match(rets.get(c, ('',))[0]) for c in calls.get(addr, ())):
                # its callee returns a vector (in v1...), which Ghidra's C doesn't see: the caller's C uses what it
                # passed in instead (82572AF8 stored its own v1 after 825370F0, 9 Dec: always wrong). 7 lifted, 0 kept
                raise Reject('calls a function with a vector result')
            c, f = cfix(f)
            if SELF_POINTER.search(c):
                raise Reject('Ghidra stores a string buffer pointer into the buffer')
            if len(c) > 150000:  # 82750DE0, the 74 KB D3D function: too big for this lifter to finish
                raise Reject('too big')
            if 'halt_baddata' in c:
                raise Reject('Ghidra warning: bad instruction data')
            for w in re.findall(r'WARNING: ([^*]*)\*/', c):
                if not HARMLESS.search(w):
                    raise Reject('Ghidra warning: ' + re.sub(r'0x[0-9a-f]+|\d+', 'N', w.strip())[:40])
            # a mangled function name in the definition (?$TRefCountedObject@VCCarDynamics@@::vf1_4E0, the reference
            # counts the substep calls: C can't parse it, 10 Dec): the function's own FUN_ name
            c = re.sub(r'^([A-Za-z_][\w \*]*?[ \*])([^\s(]*[?$@:][^\s(]*)\s*\(', lambda m: m.group(1) + 'FUN_%08x(' % addr, c, count=1, flags=re.M)
            src, found = prepare(c, names_by_raw)
            names = {'FUN_%08x' % a: a for a in []}
            for m in re.finditer(r'\b(?:FUN|thunk_FUN)_([0-9a-f]{8})\b', src):
                names[m.group(0)] = int(m.group(1), 16)
            for ident in set(re.findall(r'\b[A-Za-z_]\w*\b', src)):
                if ident in names_by_raw:
                    names[ident] = names_by_raw[ident]
                elif ident in ambiguous:
                    # a name several functions share (shared::vf4_2_classes): the one this function's code calls
                    cands = [x for x in ambiguous[ident] if x in calls.get(addr, ())]
                    if len(cands) == 1:
                        names[ident] = cands[0]
            names.update(found)
            # opaque type names in casts and declarations
            extra = set(re.findall(r'\(\s*(\w+)\s*\*+\s*\)', src)) | set(re.findall(r'^\s*(\w+)\s+\**\w+\s*(?:\[\w+\])?\s*;', src, re.M))
            builtin = set(INT) | {'bool', 'code', 'void', 'float', 'double', 'char', 'short', 'int', 'return', 'goto'}
            hdr = HEADER + ''.join('typedef int %s;\n' % e for e in sorted(extra - builtin) if not e.isdigit())
            # the function's own name may be qualified; give it a plain one
            try:
                ast = parser.parse(hdr + src)
            except Exception as e:
                raise Reject('parse')
            fn = [d for d in ast.ext if isinstance(d, c_ast.FuncDef)]
            if len(fn) != 1:
                raise Reject('parse')
            # a thunk (`b target` as its first instruction): Ghidra's C is the target's body, so its frame is the
            # target's (82384EC8 -> 82384090, 30 Nov: scanned as frameless, its callee's frame overwrote the locals
            # it returns; the vinyl editor drew no shapes)
            start = addr
            for _ in range(4):
                w0 = struct.unpack_from('>I', img, start - IMAGE_BASE)[0]
                if w0 >> 26 != 18 or w0 & 1:
                    break
                d = w0 & 0x03FFFFFC
                d = d - 0x04000000 if d & 0x02000000 else d
                start = d if w0 & 2 else start + d
                # a thunk to an import stub: Ghidra's C is the stub's, empty (82426E38 -> KeQuerySystemTime
                # lifted as `return param_r3;`; with its neighbours the vinyl editor drew shapes grey, 30 Nov)
                if start in import_stubs:
                    raise Reject('thunk to an import')
            o = struct.unpack_from('>16I', img, start - IMAGE_BASE)
            frame = 0
            for w in o:
                if w >> 16 == 0x9421:
                    frame = -(w & 0xFFFF) + 0x10000 if w & 0x8000 else 0
                    break
                # the function ended (blr, bctr, b) without a frame: a short one's 16 words run into the next
                # function's prologue (1,457 lifted with a stranger's frame; 821E3F88 then tail-called with r1 128 low)
                if w in (0x4E800020, 0x4E800420) or (w >> 26 == 18 and not w & 1):
                    break
            lifter = Lifter(f, names, rets, frame, known, sigs, setups.get(addr, {}), livein, imports)
            lifter.overridden = f['addr'] in overridden
            lifter.vecsets = vecsets.get(f['addr'], set())
            lifter.vecsites = vecsites.get(f['addr'], [])
            lifter.fused = addr in fused
            lifter.fround = addr in fround
            lifter.fchains = fchains.get(addr, [])
            lifter.convs = convs.get(addr, (1, 1))
            lifter.f1only = addr in f1only
            lifter.mulint = addr in mulint
            lifter.fselonly = addr in fselonly
            lifter.pairs = pairs.get(addr, {})
            lifter.extended = extended.get(addr, set())
            code = lifter.lift(fn[0])
            if lifter.i2f_mem and lifter.convs[0] and lifter.i2f_other >= lifter.convs[0]:
                again = Lifter(f, names, rets, frame, known, sigs, setups.get(addr, {}), livein, imports)
                for k_ in ('overridden', 'vecsets', 'vecsites', 'fround', 'fused', 'fchains', 'convs', 'mulint', 'fselonly', 'pairs', 'f1only', 'extended'):
                    setattr(again, k_, getattr(lifter, k_))
                again.reinterp_mem = True
                code, lifter = again.lift(fn[0]), again
            if f['addr'] in partial:
                code = bail_unchecked(code, partial[f['addr']], lifter.nblocks, rerunnable)
            done.append((addr, code, lifter.ret_kind, lifter.nblocks))
            reasons['lifted'] += 1
        except Reject as e:
            r = str(e)
            reasons['unknown name' if r.startswith('unknown name') else r.split(':')[0][:60]] += 1
            why[f['addr']] = r
        except RecursionError:
            reasons['too deep'] += 1

    os.makedirs(out_dir, exist_ok=True)
    for old in os.listdir(out_dir):
        if old.endswith('.cpp') or old == 'logged.h':
            os.remove(os.path.join(out_dir, old))
    per = 400
    for i in range(0, len(done), per):
        with open(os.path.join(out_dir, 'lift_%03d.cpp' % (i // per)), 'w', encoding='utf-8') as out:
            out.write('// Lifted by tools/decomp/lift.py from Ghidra\'s C: the game\'s own code, keep out of the repository.\n')
            out.write('#include <bit>\n\n#include "decomp/lift.h"\n#include "ppc_recomp_shared.h"\n#include "decomp/lift_vmx.h"\n%s\n'
                      % ('#include "logged.h"\n' if LOGGED_USED else ''))
            if i == 0:
                # what a check's lifted run can't follow a call through a pointer into: hooks, vector and block
                # stores, and whatever calls those
                out.write('static const uint32_t kUnfollowable[] = { %s };\n' % ', '.join('0x%08X' % h for h in sorted(impure)))
                out.write('static const bool kListed = (LiftRegisterHooked(kUnfollowable, %d), true);\n\n' % len(impure))
            for addr, code, rk, nb in done[i:i + per]:
                out.write(code + '\n')
                out.write('PPC_FUNC_IMPL(__imp__sub_%08X);\n' % addr)
                out.write('PPC_FUNC(sub_%08X)\n{\n    LIFT_DIRECT(__imp__sub_%08X, lifted_%08X, %d);\n    static LiftStats s(0x%08X, %s, %d, 0x%X);\n    LiftRun(s, ctx, base, __imp__sub_%08X, lifted_%08X);\n}\n\n'
                          % (addr, addr, addr, (4 if 'LIFT_BAIL_LOGGED' in code else 3 if 'LIFT_BAIL_UNDO' in code else 2 if 'LIFT_BAIL_RESTORE' in code else int('LIFT_BAIL(' in code)) + (8 if 'LIFT_VSAVE' in code else 0), addr, rk, nb, outs_of(liveout.get(addr, 0), rk), addr, addr))
    if LOGGED_USED:
        if 'indirect' in LOGGED_USED:
            rt = json.load(open(os.path.join(ROOT, 'out', 'decomp', 'rtti.json')))
            ran = os.environ.get('LIFT_RAN') or os.path.join(os.path.dirname(os.path.abspath(argv[1])), 'addresses.txt')
            ran = {int(a, 16) for a in open(ran).read().split()} if os.path.exists(ran) else None
            for v in (rt.values() if isinstance(rt, dict) else rt):
                for t in v.get('vtables', []):
                    VIRTUALS.update(int(f, 16) for f in t['functions'] if ran is None or int(f, 16) in ran)
        write_logged(out_dir, calls, ppc, set(hooked))
    with open(os.path.join(out_dir, 'reasons.tsv'), 'w') as f:  # each function left out, and why
        for a, r in sorted(why.items()):
            f.write('%s\t%s\n' % (a, r))
    with open(os.path.join(out_dir, 'report.tsv'), 'w') as rep:
        for r, n in reasons.most_common():
            rep.write('%d\t%s\n' % (n, r))
    print('lifted %d of %d (%s)' % (reasons['lifted'], len(funcs) if keep is None else len(keep),
                                     ', '.join('%s %d' % (r, n) for r, n in reasons.most_common(12) if r != 'lifted')))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
