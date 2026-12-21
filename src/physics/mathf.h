// The float operations whose rounding the game's results depend on, and its small table helpers.
#pragma once

#include <cmath>

#include "decomp/lift_vmx.h"
#include "physics/guest.h"

namespace physics
{
// a * b + c, a * b - c and c - a * b rounded once (fmadds, fmsubs, fnmsubs); the plain operators round each step
inline float MulAdd(float a, float b, float c) { return float(double(a) * double(b) + double(c)); }
inline float MulSub(float a, float b, float c) { return float(double(a) * double(b) - double(c)); }
inline float SubMul(float c, float a, float b) { return float(-(double(a) * double(b) - double(c))); }
inline float Sqrt(float x) { return float(std::sqrt(double(x))); }

// the compiler's branch-free select (fsel): a unless test is negative (or not a number)
inline float Select(float test, float a, float b) { return test >= 0.0f ? a : b; }
inline float AtMost(float x, float hi) { return Select(x - hi, hi, x); }
inline float AtLeast(float x, float lo) { return Select(x - lo, x, lo); }
inline float Clamp(float x, float lo, float hi) { return AtLeast(AtMost(x, hi), lo); }

// The line through (x0, y0) and (x1, y1), flat outside them
inline float Ramp(float x, float x0, float y0, float x1, float y1)
{
    const float d = x0 - x1;
    const float lo = Select(d, x1, x0), hi = Select(d, x0, x1);
    const float inside = MulAdd((x - lo) / (hi - lo), y1 - y0, y0);
    return Select(lo - x, y0, Select(x - hi, y1, inside));
}

// The game's own function, for the parts not written out here: r3 and up to three floats in, f1 back. The recompiled
// code changes no register the model holds; its frame goes below the caller's.
template <typename... F> inline float CallGame(PPCFunc* f, uint8_t* base, uint32_t r3, F... floats);

// A table of evenly spaced values, linear between them, its ends held (the game's 82675708)
struct Curve : Object
{
    FIELD(uint32_t, count, 0x0);
    FIELD(float, first, 0x4);
    FIELD(float, last, 0x8);
    FIELD(float, perStep, 0xC); // 1 / step
    FIELD(float, step, 0x10);
    ARRAY(float, value, 0x14);

    float operator()(float x) const
    {
        const float d = first - last;
        const float hi = Select(d, first, last), lo = Select(d, last, first);
        const float along = Clamp(x, lo, hi) - first;
        const uint32_t cell = std::min(uint32_t(int64_t(perStep * along)), count - 2);
        const float part = SubMul(along, step, float(int32_t(cell))) * perStep;
        return MulAdd(part, value[cell + 1] - value[cell], value[cell]);
    }
};

// ---- vectors, as the vector unit computes them (denormals flushed while it does) ----------------------------------
inline thread_local PPCContext* t_context = nullptr; // set for each model call (PHYSICS_MODEL): it holds the flush mode

template <typename... F> inline float CallGame(PPCFunc* f, uint8_t* base, uint32_t r3, F... floats)
{
    PPCContext& ctx = *t_context;
    const uint32_t r1 = ctx.r1.u32;
    ctx.r1.u32 = r1 - 512;
    ctx.r3.u64 = r3;
    PPCRegister* f1 = &ctx.f1;
    ((f1++->f64 = floats), ...);
    f(ctx, base);
    ctx.r1.u32 = r1;
    ctx.fpscr.disableFlushMode();
    return float(ctx.f1.f64);
}

struct Vector
{
    lift::V128 v; // x y z w, x in the top word

    float operator[](int i) const { return std::bit_cast<float>(lift::vmx::W(v, 3 - i)); }
    static Vector All(float f)
    {
        const uint32_t b = std::bit_cast<uint32_t>(f);
        return { lift::vmx::FromW(b, b, b, b) };
    }
};
template <typename F> inline Vector OnVectorUnit(F op)
{
    const Vector r{ op(*t_context) };
    t_context->fpscr.disableFlushMode();
    return r;
}
inline Vector operator+(Vector a, Vector b) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Add(c, a.v, b.v); }); }
inline Vector operator-(Vector a, Vector b) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Sub(c, a.v, b.v); }); }
inline Vector operator*(Vector a, float s) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Mul(c, a.v, Vector::All(s).v); }); }
inline Vector MulAdd(Vector a, float s, Vector b) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::MAdd(c, a.v, Vector::All(s).v, b.v); }); }
inline float Dot(Vector a, Vector b)
{
    return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Dot3(c, a.v, b.v); })[0];
}
inline Vector Cross(Vector a, Vector b)
{
    using namespace lift::vmx;
    return OnVectorUnit([&](PPCContext& c)
    {
        const lift::V128 p = Mul(c, Permwi(a.v, 0x63), Permwi(b.v, 0x87));
        return NMSub(c, Permwi(a.v, 0x87), Permwi(b.v, 0x63), p);
    });
}
// by the reciprocal square root estimate and one Newton step
inline float Length(Vector a)
{
    using namespace lift::vmx;
    return OnVectorUnit([&](PPCContext& c)
    {
        const lift::V128 half = CvtS(c, Spltisw(1), 1);
        const lift::V128 sq = Dot3(c, a.v, a.v);
        const lift::V128 est = RSqrtE(c, sq);
        const lift::V128 step = NMSub(c, Mul(c, sq, half), Mul(c, est, est), half);
        const lift::V128 root = Mul(c, sq, MAdd(c, est, step, est));
        return Sel(root, sq, CmpEq(c, sq, Spltisw(0)));
    })[0];
}

// The game's vector-times-matrix (82572F48) works out x, y and z and stores a whole vector: the fourth lane is what
// the stack held, `frame` bytes under the function that calls it. Nothing uses it, but it's in the stored bytes.
struct Matrix : Object
{
    float operator()(int row, int column) const { return lift::Load<float>(base, at + row * 16 + column * 4); }
};
inline Vector Transform(Vector a, Matrix m, uint32_t frame)
{
    const auto lane = [&](int c) { return MulAdd(m(0, c), a[0], MulAdd(m(2, c), a[2], m(1, c) * a[1])); };
    const float x = lane(0), y = lane(1), z = lane(2);
    return { lift::vmx::FromW(lift::Load<uint32_t>(m.base, t_context->r1.u32 - frame - 4), std::bit_cast<uint32_t>(z),
                              std::bit_cast<uint32_t>(y), std::bit_cast<uint32_t>(x)) };
}

#define VECTOR(name, offset)                                                                         \
    Vector get_##name() const { return { lift::LoadV(base, (at + (offset)) & ~0xFu) }; }              \
    void put_##name(Vector v) const { lift::StoreV(base, (at + (offset)) & ~0xFu, v.v); }             \
    __declspec(property(get = get_##name, put = put_##name)) Vector name
} // namespace physics
