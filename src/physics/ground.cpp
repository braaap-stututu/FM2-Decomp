// The ground's triangles and the bumps of its surfaces, which are no part of the triangles (the game's 82575FC0, 82575D28,
// 82575A60, 82574CE0; 82672898, 82672630, 826757A8).
#include "physics/ground.h"
#include "physics/rotation.h"

namespace physics
{
// ---- how far a point is from a triangle ---------------------------------------------------------------------------
namespace triangle_distance
{
PHYSICS_BRANCHES
struct Point3
{
    double x, y, z;
};
static Point3 operator-(Point3 a, Point3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static double Dot(Point3 a, Point3 b) { return a.x * b.x + (a.z * b.z + a.y * b.y); }

// The square of it. The nearest point is a + s * (b - a) + t * (c - a): where the plane's own is outside the triangle, on
// the edge or corner that side
static double Squared(Point3 p, Point3 a, Point3 b, Point3 c)
{
    const Point3 ab = b - a, ac = c - a, pa = a - p;
    const double abab = Dot(ab, ab), abac = Dot(ac, ab), acac = Dot(ac, ac), paab = Dot(pa, ab), paac = Dot(pa, ac), papa = Dot(pa, pa);
    const auto atA = [&] { return papa; };
    const auto atB = [&] { return (paab * 2.0 + papa) + abab; };
    const auto atC = [&] { return (paac * 2.0 + papa) + acac; };
    const auto onAB = [&] { return ((-1.0 / abab) * paab) * paab + papa; };
    const auto onAC = [&] { return ((-1.0 / acac) * paac) * paac + papa; };
    const double between = (abab - abac * 2.0) + acac; // the edge from b to c, squared
    const auto onBC = [&](double s, double t)
    {
        const double first = paab * 2.0 + (t * abac + s * abab), second = paac * 2.0 + (t * acac + s * abac);
        return (second * t + first * s) + papa;
    };

    const double size = std::fabs(acac * abab - abac * abac), full = size > 1e-08 ? size : 1e-08;
    const double s = paac * abac - paab * acac, t = paab * abac - paac * abab; // (times full)
    double found;
    IF (!(t + s > full))
    {
        IF (!(s >= 0.0))
        {
            IF (!(t >= 0.0) && paab < 0.0)
                found = -paab < abab ? onAB() : atB();
            else
                found = paac >= 0.0 ? atA() : -paac < acac ? onAC() : atC();
        }
        else IF (t >= 0.0)
            return 0.0; // inside
        else
            found = !(paab < 0.0) ? atA() : -paab < abab ? onAB() : atB();
    }
    else IF (!(s >= 0.0))
    {
        const double c2 = paac + acac, b2 = paab + abac;
        IF (c2 > b2)
        {
            const double part = c2 - b2;
            found = part < between ? onBC(part / between, 1.0 - part / between) : atB();
        }
        else
            found = !(c2 > 0.0) ? atC() : paac >= 0.0 ? atA() : onAC();
    }
    else IF (!(t >= 0.0))
    {
        const double b2 = paab + abab, c2 = paac + abac;
        IF (b2 > c2)
        {
            const double part = b2 - c2;
            found = part < between ? onBC(1.0 - part / between, part / between) : atC();
        }
        else
            found = !(b2 > 0.0) ? atB() : paab >= 0.0 ? atA() : onAB();
    }
    else
    {
        const double part = ((paac + acac) - abac) - paab;
        found = !(part > 0.0) ? atC() : part < between ? onBC(part / between, 1.0 - part / between) : atB();
    }
    return std::fabs(found);
}
PHYSICS_MODEL(82575D28, Float, 0x0)
{
    ctx.f1.f64 = Squared({ ctx.f1.f64, ctx.f2.f64, ctx.f3.f64 }, { ctx.f4.f64, ctx.f5.f64, ctx.f6.f64 }, { ctx.f7.f64, ctx.f8.f64, ctx.f9.f64 },
                         { ctx.f10.f64, ctx.f11.f64, ctx.f12.f64 });
}
} // namespace triangle_distance

// ---- the triangle -------------------------------------------------------------------------------------------------
namespace triangle
{
PHYSICS_BRANCHES
bool Within(Contact ground, Vector point, float radius)
{
    using namespace triangle_distance;
    const auto wide = [](Vector v) { return Point3{ v[0], v[1], v[2] }; };
    const Point3 p = wide(point), a = wide(ground.corner(0).position), n = wide(ground.normal);
    const double over = (p.x - a.x) * n.x + ((p.z - a.z) * n.z + (p.y - a.y) * n.y);
    const Point3 on{ -(over * n.x - p.x), -(over * n.y - p.y), -(over * n.z - p.z) }; // in its plane
    return Squared(on, a, wide(ground.corner(1).position), wide(ground.corner(2).position)) < double(radius * radius);
}
PHYSICS_MODEL(82575FC0, Int, 0x0)
{
    ctx.r3.u64 = Within(Contact{ { base, ctx.r3.u32 } }, { lift::VGet(ctx.v1) }, float(ctx.f1.f64));
}
} // namespace triangle

namespace smooth_normal
{
PHYSICS_BRANCHES
// A corner's normal, in a word: 11 bits for x and z, 10 for y
static Vector Unpack(uint32_t bits, float unused)
{
    const auto part = [](uint32_t top, int shift) { return float(int32_t(top) >> shift); };
    return Point(part(bits << 21, 21) * 0.0009775171056389809f, part(bits, 22) * 0.001956947147846222f,
                 part(bits << 10, 21) * 0.0009775171056389809f, unused);
}
static Vector At(Contact ground, Vector point)
{
    const StackFrame frame(ground.base, 160);
    const Vector normal = ground.normal;
    IF (std::fabs(normal[1]) < 0.00100000005f)
        return normal; // it stands upright
    const Corner a = ground.corner(0), b = ground.corner(1), c = ground.corner(2);
    const Vector p = MulAdd(normal, -Dot(point - a.position, normal), point); // in its plane
    // the shares of the corners by the areas opposite them, seen from above
    const float ax = a.x, az = a.z, bx = b.x, bz = b.z, cx = c.x, cz = c.z, px = p[0], pz = p[2];
    const float area = MulAdd(cz, bx, SubMul(MulAdd(cx - bx, az, bz * ax), bz, cx) - cz * ax);
    IF (std::fabs(area) < 9.99999975e-05f)
        return normal;
    const float whole = 1.0f / area;
    const float ofB = whole * SubMul(MulAdd(cz, px, SubMul(MulSub(az, cx, cz * ax), az, px)) + pz * ax, pz, cx);
    const float ofC = whole * MulAdd(pz, bx, SubMul(MulAdd(px - bx, az, bz * ax), bz, px) - pz * ax);
    const float ofA = (1.0f - ofB) - ofC;
    // (the fourth lanes: what the stack held, as in Transform)
    const auto left = [&](uint32_t at) { return lift::Load<float>(frame.base, frame.at + at); };
    const Vector na = Unpack(a.normalBits, left(124)), nb = Unpack(b.normalBits, p[3]), nc = Unpack(c.normalBits, left(140));
    return Normalize(MulAdd(nc, ofC, MulAdd(na, ofA, nb * ofB)));
}
PHYSICS_MODEL(82575A60, None, 0x0)
{
    const Contact ground{ { base, ctx.r4.u32 } };
    lift::StoreV(base, ctx.r3.u32, At(ground, { lift::VGet(ctx.v1) }).v);
}
} // namespace smooth_normal
Vector triangle::SmoothNormal(Contact ground, Vector point) { return smooth_normal::At(ground, point); }

namespace contact_copy
{
PHYSICS_BRANCHES
// The copy has the corners in itself: the ground's own may be gone by the next frame
static void Copy(Contact to, Contact from)
{
    to.kind = from.kind;
    to.surface = from.surface;
    to.normal = from.normal;
    for (uint32_t i = 0; i < 3; i++)
    {
        const uint32_t own = to.at + 0x20 + i * 32, source = from.corner(i).at;
        for (uint32_t k = 0; k < 32; k += 8)
            lift::Store<uint64_t>(to.base, own + k, lift::Load<uint64_t>(to.base, source + k));
        lift::Store<uint32_t>(to.base, to.at + 4 + i * 4, own);
    }
}
PHYSICS_MODEL(82574CE0, None, 0x0)
{
    Copy(Contact{ { base, ctx.r3.u32 } }, Contact{ { base, ctx.r4.u32 } });
}
} // namespace contact_copy
void triangle::Copy(Contact to, Contact from) { contact_copy::Copy(to, from); }

// ---- the bumps ----------------------------------------------------------------------------------------------------
namespace surface_bumps
{
PHYSICS_BRANCHES
// A square of 64 by 64 heights, over and over, with a smooth surface through them
static float Pattern(SurfaceTable table, float x, float z)
{
    const float left = float(std::floor(double(x))), low = float(std::floor(double(z)));
    const uint32_t column = uint32_t(int64_t(left)), line = uint32_t(int64_t(low));
    float across[4];
    for (uint32_t i = 0; i < 4; i++)
    {
        const auto at = [&](uint32_t k) { return table.bumps[((line + i - 1) & 63) * 64 + ((column + k - 1) & 63)]; };
        across[i] = SmoothCurve::Between(at(0), at(1), at(2), at(3), x - left);
    }
    return SmoothCurve::Between(across[0], across[1], across[2], across[3], z - low);
}
bool Any(Surface surface) { return surface.bumpHeight > 9.99999975e-05f && surface.bumpsPerMetre > 9.99999975e-05f; }
float Height(SurfaceTable table, Surface surface, Vector point)
{
    IF (!Any(surface))
        return 0.0f;
    const float scale = surface.bumpsPerMetre;
    return Pattern(table, point[0] * scale, point[2] * scale) * surface.bumpHeight;
}
PHYSICS_MODEL(82672898, Float, 0x0)
{
    ctx.f1.f64 = Height(SurfaceTable{ { base, ctx.r3.u32 } }, Surface{ { base, ctx.r4.u32 } }, { lift::VGet(ctx.v1) });
}
} // namespace surface_bumps
} // namespace physics

PHYSICS_REPLACE(82575D28, physics::triangle_distance)
PHYSICS_REPLACE(82575FC0, physics::triangle)
PHYSICS_REPLACE(82575A60, physics::smooth_normal)
PHYSICS_REPLACE(82574CE0, physics::contact_copy)
PHYSICS_REPLACE(82672898, physics::surface_bumps)
