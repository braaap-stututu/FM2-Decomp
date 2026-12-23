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

inline float Share(uint8_t pedal) { return float(pedal) * 0.003921569f; } // of 255: a pedal's place, 0-1
inline float StickShare(int stick) { return float(stick) * 0.007874016f; } // of 127: -1 to 1

// the compiler's branch-free select (fsel): a unless test is negative (or not a number)
inline float Pick(float test, float a, float b) { return test >= 0.0f ? a : b; }
inline float Select(float test, float a, float b, Place at = Place::current(), int part = 0)
{
    NoteSide(at, part, test >= 0.0f);
    return Pick(test, a, b);
}
inline float AtMost(float x, float hi, Place at = Place::current(), int part = 0) { return Select(x - hi, hi, x, at, part); }
inline float AtLeast(float x, float lo, Place at = Place::current(), int part = 0) { return Select(x - lo, x, lo, at, part); }
inline float Clamp(float x, float lo, float hi, Place at = Place::current()) { return AtLeast(AtMost(x, hi, at, 1), lo, at, 2); }
// the lower and the higher of two limits (the game sorts its limits before it uses them)
inline float Lower(float a, float b) { return Pick(a - b, b, a); }
inline float Higher(float a, float b) { return Pick(a - b, a, b); }

// The line through (x0, y0) and (x1, y1), flat outside them
inline float Ramp(float x, float x0, float y0, float x1, float y1, Place at = Place::current())
{
    const float lo = Lower(x0, x1), hi = Higher(x0, x1);
    const float inside = MulAdd((x - lo) / (hi - lo), y1 - y0, y0);
    return Select(lo - x, y0, Select(x - hi, y1, inside, at, 1), at, 2);
}

// From one value towards another, by no more than a step (the game's 82574330)
inline float Approach(float from, float to, float step)
{
    if (to - from > step)
        return from + step;
    if (to - from < -step)
        return from - step;
    return to;
}

// 1, but not to the compiler: the game multiplies by it, and that isn't nothing on the vector unit
inline float One()
{
    float one = 1.0f;
    __asm__("" : "+x"(one));
    return one;
}

// The game's own function, for the parts not written out here: r3 and up to three floats in, f1 back. The recompiled
// code changes no register the model holds. Callers have a StackFrame of the game function's size: the check compares
// what the called function finds on the stack too.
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
        const float along = Clamp(x, Lower(first, last), Higher(first, last)) - first;
        const uint32_t cell = std::min(uint32_t(int64_t(perStep * along)), count - 2);
        const float part = SubMul(along, step, float(int32_t(cell))) * perStep;
        return MulAdd(part, value[cell + 1] - value[cell], value[cell]);
    }
};

// A table of evenly spaced values from 0 on, with a smooth curve through them (Catmull-Rom; past either end it goes on
// as straight as it was)
struct SmoothCurve : Object
{
    FIELD(float, last, 0x0);
    FIELD(float, perStep, 0x4); // 1 / step
    FIELD(uint32_t, count, 0x8);
    ARRAY(float, value, 0xC);

    // From b (part 0) to c (part 1), a and d their neighbours (the game's 82574368)
    static float Between(float a, float b, float c, float d, float part)
    {
        const float square = part * part, cube = square * part, half = part * 0.5f;
        const float cubeHalf = cube * 0.5f, cubeMore = cube * 1.5f;
        const float ofA = (square - cubeHalf) - half, ofB = SubMul(cubeMore, square, 2.5f) + 1.0f;
        const float ofC = MulSub(square, 2.0f, cubeMore) + half, ofD = SubMul(cubeHalf, square, 0.5f);
        return MulAdd(ofA, a, MulAdd(ofC, c, MulAdd(ofB, b, ofD * d)));
    }
    float operator()(float x) const
    {
        const float along = Clamp(x, Lower(0.0f, last), Higher(0.0f, last)) * perStep;
        const uint32_t end = count - 1;
        const uint32_t cell = std::min(uint32_t(int64_t(along)), end), next = std::min(cell + 1, end);
        const float b = value[cell], c = value[next];
        const float a = cell != 0 ? value[cell - 1] : (b - c) + b;
        const float d = next < end ? value[next + 1] : (c - b) + c;
        return Between(a, b, c, d, along - float(std::floor(double(along))));
    }
};

// ---- vectors, as the vector unit computes them (denormals flushed while it does) ----------------------------------
inline thread_local PPCContext* t_context = nullptr; // set for each model call (PHYSICS_MODEL): it holds the flush mode

template <typename... F> inline float CallGame(PPCFunc* f, uint8_t* base, uint32_t r3, F... floats)
{
    PPCContext& ctx = *t_context;
    ctx.r3.u64 = r3;
    PPCRegister* f1 = &ctx.f1;
    ((f1++->f64 = floats), ...);
    f(ctx, base);
    ctx.fpscr.disableFlushMode();
    return float(ctx.f1.f64);
}

// An object's own function, by its place in the object's table; the other arguments are set in t_context before
inline uint32_t CallVirtual(uint8_t* base, uint32_t object, uint32_t which)
{
    PPCContext& ctx = *t_context;
    ctx.r3.u64 = object;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, object) + which));
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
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
    auto r = std::bit_cast<__m128i>(op(*t_context));
    __asm__ volatile("" : "+x"(r)); // (worked out before the mode is switched back, not after: AfterFlushOn)
    t_context->fpscr.disableFlushMode();
    return { std::bit_cast<lift::V128>(r) };
}
inline Vector operator+(Vector a, Vector b) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Add(c, a.v, b.v); }); }
inline Vector operator-(Vector a, Vector b) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Sub(c, a.v, b.v); }); }
inline Vector operator*(Vector a, float s) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Mul(c, a.v, Vector::All(s).v); }); }
inline Vector MulAdd(Vector a, float s, Vector b) { return OnVectorUnit([&](PPCContext& c) { return lift::vmx::MAdd(c, a.v, Vector::All(s).v, b.v); }); }
inline Vector operator-(Vector v) { return { v.v ^ lift::vmx::FromW(0x80000000, 0x80000000, 0x80000000, 0x80000000) }; }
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
// v without its part along a unit vector (the game's 825742C0)
inline Vector Across(Vector v, Vector unit) { return v - unit * Dot(v, unit); }
// The unit vector, by the reciprocal square root estimate and one Newton step
inline Vector Normalize(Vector a)
{
    using namespace lift::vmx;
    return OnVectorUnit([&](PPCContext& c)
    {
        const lift::V128 half = CvtS(c, Spltisw(1), 1);
        const lift::V128 sq = Dot3(c, a.v, a.v);
        const lift::V128 est = RSqrtE(c, sq);
        const lift::V128 step = NMSub(c, Mul(c, sq, half), Mul(c, est, est), half);
        return Sel(Mul(c, a.v, MAdd(c, est, step, est)), sq, CmpEq(c, sq, Spltisw(0)));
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

// The game function's own stack frame, where a result's place in it shows (Out, Transform)
struct StackFrame : Object
{
    uint32_t size;
    StackFrame(uint8_t* base, uint32_t size) : Object{ base, t_context->r1.u32 -= size }, size(size) {}
    ~StackFrame() { t_context->r1.u32 += size; }
    StackFrame(const StackFrame&) = delete;
};

// The game's vector-times-matrix (82572F48) works out x, y and z and stores a whole vector: the fourth lane is what
// the stack held under its caller's frame. Nothing uses it, but it's in the stored bytes.
struct Matrix : Object
{
    float operator()(int row, int column) const { return lift::Load<float>(base, at + row * 16 + column * 4); }
};
inline Vector Transform(Vector a, Matrix m)
{
    const auto lane = [&](int c) { return MulAdd(m(0, c), a[0], MulAdd(m(2, c), a[2], m(1, c) * a[1])); };
    const float x = lane(0), y = lane(1), z = lane(2);
    return { lift::vmx::FromW(lift::Load<uint32_t>(m.base, t_context->r1.u32 - 4), std::bit_cast<uint32_t>(z),
                              std::bit_cast<uint32_t>(y), std::bit_cast<uint32_t>(x)) };
}

#define VECTOR(name, offset)                                                                         \
    Vector get_##name() const { return { lift::LoadV(base, (at + (offset)) & ~0xFu) }; }              \
    void put_##name(Vector v) const { lift::StoreV(base, (at + (offset)) & ~0xFu, v.v); }             \
    __declspec(property(get = get_##name, put = put_##name)) Vector name

// A vector a function gives back through memory. Those that say "none" write three zeros and leave the fourth lane as
// it was, so callers keep these where the game does (in the frame of its own function)
struct Out : Object
{
    VECTOR(all, 0x0);
    ARRAY(float, axis, 0x0);
    void none() const { axis[2] = 0.0f, axis[1] = 0.0f, axis[0] = 0.0f; }
    void add(Vector v) const { all = all + v; }
};
} // namespace physics
