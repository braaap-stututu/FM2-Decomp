// Four equations at once (the game's 82572AF8 -> 821E7498, 825370F0) and tangents (its C library's 8242DD68, 8242D7A0, 8242D888).
#include "physics/solve.h"

#include "ppc_recomp_shared.h"

namespace physics
{
// ---- a * x = b, by the inverse of a -------------------------------------------------------------------------------
namespace solve
{
PHYSICS_BRANCHES
// What two columns (left, right) make of each pair of rows: p's left * q's right - q's left * p's right
struct Minors
{
    float r01, r02, r03, r12, r13, r23;
};
static Vector Four(float a, float b, float c, float d) { return Point(a, b, c, d); }

static Minors Of(const Matrix4& a, int left, int right)
{
    using namespace lift::vmx;
    const auto l = [&](int r) { return a.m[r][left]; };
    const auto g = [&](int r) { return a.m[r][right]; };
    const auto pairs = [](Vector pl, Vector qr, Vector ql, Vector pr)
    { return OnVectorUnit([&](PPCContext& c) { return NMSub(c, ql.v, pr.v, Mul(c, pl.v, qr.v)); }); };
    const Vector first = pairs(Four(l(0), l(0), l(0), l(1)), Four(g(1), g(2), g(3), g(2)), Four(l(1), l(2), l(3), l(2)), Four(g(0), g(0), g(0), g(1)));
    const Vector rest = pairs(Four(l(1), l(2), 0, 0), Four(g(3), g(3), 0, 0), Four(l(3), l(3), 0, 0), Four(g(1), g(2), 0, 0));
    return { first[0], first[1], first[2], first[3], rest[0], rest[1] };
}
// A row of the inverse, times the determinant: from a third column and the other two's minors. Every other row has the
// opposite signs
static Vector Row(const float (&c)[4], const Minors& m, bool odd)
{
    using namespace lift::vmx;
    const auto sum = [](Vector a, Vector am, Vector b, Vector bm, Vector c, Vector cm)
    { return OnVectorUnit([&](PPCContext& ctx) { return MAdd(ctx, c.v, cm.v, NMSub(ctx, b.v, bm.v, Mul(ctx, a.v, am.v))); }); };
    if (!odd)
        return sum(Four(c[1], c[2], c[0], c[1]), Four(m.r23, m.r03, m.r13, m.r02), //
                   Four(c[2], c[3], c[1], c[2]), Four(m.r13, m.r02, m.r03, m.r01), //
                   Four(c[3], -c[0], c[3], -c[0]), Four(m.r12, m.r23, m.r01, m.r12));
    return sum(Four(c[2], c[0], c[1], c[0]), Four(m.r13, m.r23, m.r03, m.r12), //
               Four(c[3], c[2], c[3], c[1]), Four(m.r12, m.r03, m.r01, m.r02), //
               Four(-c[1], c[3], -c[0], c[2]), Four(m.r23, m.r02, m.r13, m.r01));
}
} // namespace solve
Vector Solve(const Matrix4& a, Vector b)
{
    using namespace lift::vmx;
    float column[4][4];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            column[c][r] = a.m[r][c];
    const solve::Minors right = solve::Of(a, 2, 3), left = solve::Of(a, 0, 1);
    const Vector rows[4] = { solve::Row(column[1], right, false), solve::Row(column[0], right, true), //
                             solve::Row(column[3], left, false), solve::Row(column[2], left, true) };
    const Vector first = Point(column[0][0], column[0][1], column[0][2], column[0][3]), one = Vector::All(1.0f);
    // 1 / the determinant: the vector unit's estimate and two Newton steps
    const Vector scale = OnVectorUnit([&](PPCContext& c)
    {
        const lift::V128 det = Dot4(c, rows[0].v, first.v), guess = RecipE(c, det);
        const lift::V128 once = MAdd(c, guess, NMSub(c, det, guess, one.v), guess);
        const lift::V128 twice = MAdd(c, once, NMSub(c, det, once, one.v), once);
        return Sel(guess, twice, CmpEq(c, once, once));
    });
    float x[4];
    for (int i = 0; i < 4; i++)
        x[i] = OnVectorUnit([&](PPCContext& c) { return Dot4(c, b.v, Mul(c, rows[i].v, scale.v)); })[0];
    return Point(x[0], x[1], x[2], x[3]);
}
namespace solve
{
PHYSICS_MODEL(82572AF8, None, 0x0)
{
    Matrix4 a;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            a.m[r][c] = lift::Load<float>(base, ctx.r4.u32 + r * 16 + c * 4);
    lift::StoreV(base, ctx.r3.u32, Solve(a, { lift::VGet(ctx.v1) }).v);
}
} // namespace solve

// ---- tangents -----------------------------------------------------------------------------------------------------
constexpr double kPi = 3.141592653589793;

// The angle whose tangent is t / u (both positive, t / u their ratio the way that is 1 or less; turned: it is the other way round)
static double AngleOf(double ratio, bool turned)
{
    constexpr double kSqrt3 = 1.7320508075688772, kTan15 = 0.2679491924311227;
    int part = turned ? 2 : 0;
    if (ratio > kTan15) // from 30 degrees on instead
    {
        part++;
        ratio = (kSqrt3 * ratio - 1.0) / (kSqrt3 + ratio);
    }
    const double s = ratio * ratio;
    const double top = ((-0.8375829936815006 * s + -8.494624035132068) * s + -20.505855195861653) * s + -13.688768894191927;
    const double bottom = (((15.024001160028575 + s) * s + 59.57843614259735) * s + 86.15734959713025) * s + 41.06630668257578;
    double angle = top * s * ratio / bottom + ratio;
    if (part > 1)
        angle = -angle;
    static constexpr double kFrom[4] = { 0.0, 0.5235987755982989, 1.5707963267948966, 1.0471975511965979 }; // 0, 30, 90, 60 degrees
    return kFrom[part] + angle;
}
namespace arctangent
{
PHYSICS_BRANCHES
static double Of(double x)
{
    const double size = std::fabs(x);
    if (size == 0.0)
        return x;
    const double angle = size > 4.49423283715579e+307 ? kPi / 2 : size > 1.0 ? AngleOf(1.0 / size, true) : AngleOf(size, false);
    return x >= 0.0 ? angle : -angle;
}
PHYSICS_MODEL(8242D7A0, Float, 0x0)
{
    ctx.f1.f64 = Of(ctx.f1.f64);
}
} // namespace arctangent
namespace arctangent2
{
PHYSICS_BRANCHES
static double Of(double y, double x)
{
    if (x == 0.0 && y == 0.0)
        return !std::signbit(x) ? y : std::signbit(y) ? -kPi : kPi;
    const double across = std::fabs(x), up = std::fabs(y);
    double angle = kPi / 2;
    if (x != 0.0)
        angle = up > across ? AngleOf(across / up, true) : AngleOf(up / across, false);
    if (!(x >= 0.0))
        angle = kPi - angle;
    return std::signbit(y) ? -angle : angle;
}
PHYSICS_MODEL(8242D888, Float, 0x0)
{
    ctx.f1.f64 = Of(ctx.f1.f64, ctx.f2.f64);
}
} // namespace arctangent2
namespace tangent
{
PHYSICS_BRANCHES
constexpr double kFurthest = 298156826.8647902; // from there on there is no answer

// To the nearest quarter turn, then a ratio of polynomials
static double Of(double x)
{
    if (x == 0.0)
        return x;
    if (!(std::fabs(x) <= kFurthest))
        return std::bit_cast<double>(0xFFF8000000000000ull); // not a number
    const double quarters = std::nearbyint(x * 0.6366197723675814);
    const double rest = -(6.077100506303966e-11 * quarters - -(1.5707963267341256 * quarters - x)); // (pi / 2 in two parts)
    double sine = rest, cosine = 1.0;
    if (std::fabs(rest) >= 1.0536712127723509e-08)
    {
        const double s = rest * rest;
        sine = ((-(s * 1.7861707342254428e-05 - 0.003424887823589059) * s - 0.13338350006421962) * s + 1.0) * rest;
        cosine = (((s * 4.981943399378651e-07 - 0.00031181531907010027) * s + 0.025663832289440112) * s - 0.46671683339755293) * s + 1.0;
    }
    return int64_t(std::fabs(quarters)) & 1 ? cosine / -sine : sine / cosine;
}
PHYSICS_MODEL(8242DD68, Float, 0x0);
} // namespace tangent

float Atan(float x) { return float(arctangent::Of(x)); }
float Atan2(float y, float x) { return float(arctangent2::Of(y, x)); }
float Tan(float x) { return float(tangent::Of(x)); }
} // namespace physics

PHYSICS_REPLACE(82572AF8, physics::solve)
PHYSICS_REPLACE(8242D7A0, physics::arctangent)
PHYSICS_REPLACE(8242D888, physics::arctangent2)
PHYSICS_REPLACE(8242DD68, physics::tangent)
void physics::tangent::Model(PPCContext& __restrict ctx, uint8_t* base)
{
    if (std::fabs(ctx.f1.f64) <= kFurthest)
        ctx.f1.f64 = Of(ctx.f1.f64);
    else
        __imp__sub_8242DD68(ctx, base); // (the game's also tells the C library of the error)
}
