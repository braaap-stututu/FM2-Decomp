// Lifted VMX code (2 Dec 2026): the vector helpers Ghidra's C calls (vmulfp128, vectorMultiplyAddFloatingPoint, ...),
// each one exactly what XenonRecomp emits for that instruction (XenonRecomp/recompiler.cpp; FM2's config: no fused
// multiply-add, no exact estimates), so a lifted function computes the same bits as the recompiled one.
//
// A vector is lift::V128, an unsigned 128-bit integer laid out as the recompiled code's ctx.vN: the whole vector
// byte-reversed from guest order, so PPC word 0 is the top 32 bits and Ghidra's own view of it (auVar << 0x20,
// ZEXT416(1) as word 3, SUB164(v,0) as word 3) is plain integer arithmetic. Ghidra's arguments are the instruction's
// operands in order (vmaddfp v13,v13,v12,v13 is vectorMultiplyAddFloatingPoint(v13,v12,v13)). Float helpers take ctx
// and set the flush-to-zero mode first, as the recompiled instruction does.
#pragma once

#include "decomp/lift.h"

namespace lift
{
using V128 = unsigned __int128;

inline V128 VGet(const PPCVRegister& r)
{
    V128 v;
    memcpy(&v, r.u8, 16);
    return v;
}

inline void VSet(uint8_t* r, V128 v) // a vector argument into ctx.vN (lift.py: VSet(ctx.vN.u8, ...))
{
    memcpy(r, &v, 16);
}

// lvx/stvx: 16 bytes in guest (big-endian) order, through the check's overlay like every lifted load and store
inline V128 LoadV(const uint8_t* base, uint32_t a)
{
    return (V128(Load<uint64_t>(base, a)) << 64) | Load<uint64_t>(base, a + 8);
}
inline void StoreV(uint8_t* base, uint32_t a, V128 v)
{
    Store<uint64_t>(base, a, uint64_t(v >> 64));
    Store<uint64_t>(base, a + 8, uint64_t(v));
}
inline void UStoreV(uint8_t* base, uint32_t a, V128 v) // (UStore: a store a bail may take back)
{
    UStore<uint64_t>(base, a, uint64_t(v >> 64));
    UStore<uint64_t>(base, a + 8, uint64_t(v));
}

namespace vmx
{
inline simde__m128 F(V128 v)
{
    simde__m128 r;
    memcpy(&r, &v, 16);
    return r;
}
inline simde__m128i I(V128 v)
{
    simde__m128i r;
    memcpy(&r, &v, 16);
    return r;
}
inline V128 V(simde__m128 x)
{
    V128 r;
    memcpy(&r, &x, 16);
    return r;
}
inline V128 V(simde__m128i x)
{
    V128 r;
    memcpy(&r, &x, 16);
    return r;
}
inline uint32_t W(V128 v, int i) { return uint32_t(v >> (32 * i)); } // u32[i]
inline uint8_t B(V128 v, int i) { return uint8_t(v >> (8 * i)); }    // u8[i]
inline V128 FromW(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3)
{
    return V128(w0) | V128(w1) << 32 | V128(w2) << 64 | V128(w3) << 96;
}
// the 16 aligned guest bytes at a, in memory order, as PPC_GUEST_VLOAD gives them
inline simde__m128i Raw(const uint8_t* base, uint32_t a)
{
    const uint64_t lo = __builtin_bswap64(Load<uint64_t>(base, a)), hi = __builtin_bswap64(Load<uint64_t>(base, a + 8));
    return simde_mm_set_epi64x(int64_t(hi), int64_t(lo));
}

// ---- float arithmetic (flush mode on) ----
// The compiler takes the mode for no business of the arithmetic's, and moved a dot product to before the switch: a car
// almost standing still had an endless drag (22 Dec, the readable model). So an operand goes through here after it.
// (Only in the model's build yet: the lifted code has the same trouble, with denormals only; it needs a round.)
inline V128 AfterFlushOn(PPCContext& ctx, V128 a)
{
    ctx.fpscr.enableFlushMode();
#ifdef FM2_PHYSICS_MODEL
    simde__m128 x = F(a);
    __asm__ volatile("" : "+x"(x));
    a = V(x);
#endif
    return a;
}
inline V128 Add(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_add_ps(F(a), F(b))); }
inline V128 Sub(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_sub_ps(F(a), F(b))); }
inline V128 Mul(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_mul_ps(F(a), F(b))); }
inline V128 MAdd(PPCContext& ctx, V128 a, V128 b, V128 c) // operands 1 * 2 + 3
{
    a = AfterFlushOn(ctx, a);
    return V(simde_mm_add_ps(simde_mm_mul_ps(F(a), F(b)), F(c)));
}
inline V128 NMSub(PPCContext& ctx, V128 a, V128 b, V128 c) // -(operands 1 * 2 - 3)
{
    a = AfterFlushOn(ctx, a);
    return V(simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(F(a), F(b)), F(c)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
}
inline V128 Dot3(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_dp_ps(F(a), F(b), 0xEF)); }
inline V128 Dot4(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_dp_ps(F(a), F(b), 0xFF)); }
inline V128 RSqrtE(PPCContext& ctx, V128 a)
{
    a = AfterFlushOn(ctx, a);
    return V(simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(F(a))));
}
inline V128 RecipE(PPCContext& ctx, V128 a) { a = AfterFlushOn(ctx, a); return V(simde_mm_div_ps(simde_mm_set1_ps(1), F(a))); }
inline V128 CmpEq(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_cmpeq_ps(F(a), F(b))); }
inline V128 CmpGt(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_cmpgt_ps(F(a), F(b))); }
inline V128 CmpGe(PPCContext& ctx, V128 a, V128 b) { a = AfterFlushOn(ctx, a); return V(simde_mm_cmpge_ps(F(a), F(b))); }
inline V128 Min(PPCContext& ctx, V128 va, V128 vb)
{
    va = AfterFlushOn(ctx, va);
    simde__m128 a = F(va), b = F(vb);
    simde__m128 m = simde_mm_or_ps(simde_mm_min_ps(a, b), simde_mm_min_ps(b, a));
    simde__m128 q = simde_mm_or_ps(simde_mm_blendv_ps(b, a, simde_mm_cmpunord_ps(a, a)), simde_mm_castsi128_ps(simde_mm_set1_epi32(0x00400000)));
    return V(simde_mm_blendv_ps(m, q, simde_mm_cmpunord_ps(a, b)));
}
inline V128 Max(PPCContext& ctx, V128 va, V128 vb)
{
    va = AfterFlushOn(ctx, va);
    simde__m128 a = F(va), b = F(vb);
    simde__m128 m = simde_mm_and_ps(simde_mm_max_ps(a, b), simde_mm_max_ps(b, a));
    simde__m128 q = simde_mm_or_ps(simde_mm_blendv_ps(b, a, simde_mm_cmpunord_ps(a, a)), simde_mm_castsi128_ps(simde_mm_set1_epi32(0x00400000)));
    return V(simde_mm_blendv_ps(m, q, simde_mm_cmpunord_ps(a, b)));
}
// vcfsx / vcsxwfp128 / vcuxwfp128: words to floats, times 2^-scale
inline V128 CvtS(PPCContext& ctx, V128 a, uint32_t scale)
{
    a = AfterFlushOn(ctx, a);
    if (scale == 0)
        return V(simde_mm_cvtepi32_ps(I(a)));
    const float value = ldexpf(1.0f, -int32_t(scale));
    uint32_t bits;
    memcpy(&bits, &value, 4);
    return V(simde_mm_mul_ps(simde_mm_cvtepi32_ps(I(a)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(bits)))));
}
inline V128 CvtU(PPCContext& ctx, V128 a, uint32_t scale)
{
    a = AfterFlushOn(ctx, a);
    if (scale == 0)
        return V(simde_mm_cvtepu32_ps_(I(a)));
    const float value = ldexpf(1.0f, -int32_t(scale));
    uint32_t bits;
    memcpy(&bits, &value, 4);
    return V(simde_mm_mul_ps(simde_mm_cvtepu32_ps_(I(a)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(bits)))));
}

// ---- bits and lanes (no flush mode: the recompiled code sets none for these) ----
inline V128 Sel(V128 a, V128 b, V128 c) { return (a & ~c) | (b & c); } // vsel: operand 3 picks 2 over 1
// vrlimi128 vD,vB,mask,rot: vD's words where mask has a 0, vB rotated where it has a 1 (bit 0: word u32[0])
inline V128 Rlimi(V128 d, V128 b, uint32_t mask, uint32_t rot)
{
    uint32_t w[4];
    for (int i = 0; i < 4; i++)
        w[i] = mask >> i & 1 ? W(b, (i - int(rot)) & 3) : W(d, i);
    return FromW(w[0], w[1], w[2], w[3]);
}
inline V128 Shuffle(V128 a, uint32_t perm) // simde_mm_shuffle_epi32
{
    return FromW(W(a, perm & 3), W(a, perm >> 2 & 3), W(a, perm >> 4 & 3), W(a, perm >> 6 & 3));
}
inline V128 Permwi(V128 a, uint32_t imm)
{
    const uint32_t x = 3 - (imm & 3), y = 3 - (imm >> 2 & 3), z = 3 - (imm >> 4 & 3), w = 3 - (imm >> 6 & 3);
    return Shuffle(a, x | y << 2 | z << 4 | w << 6);
}
inline V128 Spltw(V128 a, uint32_t i)
{
    uint32_t p = 3 - i;
    return Shuffle(a, p | p << 2 | p << 4 | p << 6);
}
inline V128 Spltisw(int32_t imm) { const uint32_t w = uint32_t(imm); return FromW(w, w, w, w); }
inline V128 Spltisb(int32_t imm) { return V(simde_mm_set1_epi8(char(imm))); }
inline V128 MrgH(V128 a, V128 b) { return V(simde_mm_unpackhi_epi32(I(b), I(a))); } // vmrghw: unpackhi(operand 2, 1)
inline V128 MrgL(V128 a, V128 b) { return V(simde_mm_unpacklo_epi32(I(b), I(a))); }
inline V128 Slw(V128 a, V128 b)
{
    return FromW(W(a, 0) << (B(b, 0) & 0x1F), W(a, 1) << (B(b, 4) & 0x1F), W(a, 2) << (B(b, 8) & 0x1F), W(a, 3) << (B(b, 12) & 0x1F));
}
inline V128 Perm(V128 a, V128 b, V128 c) { return V(simde_mm_perm_epi8_(I(a), I(b), I(c))); }
// vsldoi vD,vA,vB,sh: simde_mm_alignr_epi8(vA, vB, 16 - sh): bytes from the concatenation vA:vB (vB low)
inline V128 Sldoi(V128 a, V128 b, uint32_t sh)
{
    const uint32_t n = 16 - sh;
    uint8_t out[16];
    for (uint32_t i = 0; i < 16; i++)
        out[i] = i + n < 16 ? B(b, i + n) : B(a, i + n - 16);
    V128 r;
    memcpy(&r, out, 16);
    return r;
}
// vupkd3d128 types 0 (D3D colour) and 1 (two shorts); lift.py rejects the others
inline V128 Upkd3d(V128 a, uint32_t type)
{
    PPCVRegister s, t;
    memcpy(s.u8, &a, 16);
    if ((type >> 2) == 0)
    {
        constexpr size_t indices[] = { 3, 0, 1, 2 };
        for (size_t i = 0; i < 4; i++)
            t.u32[i] = s.u8[indices[i]] | 0x3F800000;
    }
    else
    {
        for (size_t i = 0; i < 2; i++)
        {
            PPCRegister temp;
            temp.f32 = 3.0f;
            temp.s32 += s.s16[1 - i];
            t.f32[3 - i] = temp.f32;
        }
        t.f32[1] = 0.0f;
        t.f32[0] = 1.0f;
    }
    V128 r;
    memcpy(&r, t.u8, 16);
    return r;
}

// ---- loads and stores ----
inline V128 Lvlx(const uint8_t* base, uint32_t ea)
{
    return V(simde_mm_shuffle_epi8(Raw(base, ea & ~0xFu), simde_mm_load_si128((simde__m128i*)&VectorMaskL[(ea & 0xF) * 16])));
}
inline V128 Lvrx(const uint8_t* base, uint32_t ea)
{
    return ea & 0xF ? V(simde_mm_shuffle_epi8(Raw(base, ea & ~0xFu), simde_mm_load_si128((simde__m128i*)&VectorMaskR[(ea & 0xF) * 16]))) : V128(0);
}
// the forms vmx128.sinc gives since 5 Dec: lo = the address's low 4 bits, m = the aligned 16 bytes holding it, in
// memory order (the top byte first)
inline V128 LvlxA(uint32_t lo, V128 m) { return m << (8 * (lo & 0xF)); }
inline V128 LvrxA(uint32_t lo, V128 m)
{
    lo &= 0xF;
    return lo ? m >> (8 * (16 - lo)) : V128(0);
}
// n guest bytes from a, in memory order (the first the most significant)
inline V128 LoadBytes(const uint8_t* base, uint32_t a, int n)
{
    V128 r = 0;
    for (int i = 0; i < n; i++)
        r = r << 8 | Load<uint8_t>(base, a + i);
    return r;
}
// v with bits sh..sh+bits replaced by x's low bits (a piece of a vector assigned)
inline V128 SetPiece(V128 v, int sh, int bits, V128 x)
{
    const V128 mask = ((V128(1) << bits) - 1) << sh;
    return (v & ~mask) | ((x << sh) & mask);
}
inline V128 Lvsl(uint32_t ea) { return V(simde_mm_load_si128((simde__m128i*)&VectorShiftTableL[(ea & 0xF) * 16])); }
inline void Stvlx(uint8_t* base, V128 v, uint32_t ea)
{
    for (uint32_t i = 0; i < (16 - (ea & 0xF)); i++)
        Store<uint8_t>(base, ea + i, B(v, 15 - i));
}
inline void Stvrx(uint8_t* base, V128 v, uint32_t ea)
{
    for (uint32_t i = 0; i < (ea & 0xF); i++)
        Store<uint8_t>(base, ea - i - 1, B(v, i));
}
inline void Dcbz(uint8_t* base, uint32_t ea) // a 128-byte cache line (XenonRecomp: memset of ea & ~127)
{
    for (uint32_t i = 0; i < 128; i += 8)
        Store<uint64_t>(base, (ea & ~127u) + i, 0);
}
} // namespace vmx
} // namespace lift
