// Rotations and what the car keeps in world axes: its orientation, its inertia.
#include "physics/rotation.h"

namespace physics
{
// The game's 82743268: to the nearest half turn, then a polynomial. The cosine is the sine a quarter turn on
void SinCos(float x, float& sin, float& cos)
{
    constexpr double kPerPi = 0.3183098861837907, kPi = 3.1415926534682512, kPiRest = 1.2154201012607932e-10; // (in two parts)
    const double size = std::fabs(double(x));
    const double turns = double(int64_t(std::nearbyint(kPerPi * size)));
    const auto poly = [](double a)
    {
        static constexpr double k[] = { 2.7204790957888847e-15, -7.642917806891047e-13, 1.605893649037159e-10, -2.5052106798274583e-08,
                                        2.7557319210152756e-06, -0.0001984126984120184, 0.008333333333333165, -0.16666666666666666 };
        const double square = a * a;
        double sum = k[0];
        for (int i = 1; i < 8; i++)
            sum = sum * square + k[i];
        return (1.0 + sum * square) * a;
    };
    const auto rest = [&](double n) { return -(kPiRest * n - -(kPi * n - size)); };
    double s = poly(rest(turns)), c = poly(rest(turns - 0.5));
    if (int64_t(turns) & 1)
        s = -s, c = -c;
    s = s * (x >= 0.0f ? 1.0 : -1.0);
    if (size - 220000000.0 >= 0.0) // too far for that
        s = c = std::bit_cast<double>(0x7FF8000000000000ull);
    sin = size == 0.0 ? x : float(s);
    cos = float(c);
}

// By way of the quaternion (x y z, c)
Axes About(Vector axis, float angle)
{
    float s, c;
    SinCos(angle * 0.5f, s, c);
    const float x = axis[0] * s, y = axis[1] * s, z = axis[2] * s;
    const float x2 = x * 2.0f, y2 = y * 2.0f, z2 = z * 2.0f;
    const float xx = x2 * x, yy = y2 * y, zz = z2 * z, xy = x2 * y, xz = x2 * z, yz = y2 * z;
    const float cx = x2 * c, cy = y2 * c, cz = z2 * c;
    return { { Point((1.0f - yy) - zz, cz + xy, xz - cy),
               Point(xy - cz, (1.0f - xx) - zz, cx + yz),
               Point(cy + xz, yz - cx, (1.0f - xx) - yy) } };
}
Axes About(Vector turn)
{
    const float square = Dot(turn, turn);
    if (double(square) < 1e-12)
        return { { Point(1.0f, 0.0f, 0.0f), Point(0.0f, 1.0f, 0.0f), Point(0.0f, 0.0f, 1.0f) } };
    const float angle = Sqrt(square);
    return About(turn * (1.0f / angle), angle);
}

Axes Orthogonal(const Axes& a)
{
    const Vector first = Normalize(a.row[0]), third = Normalize(Cross(first, a.row[1]));
    return { { first, Cross(third, first), third } };
}

Vector LimitLength(Vector v, float most)
{
    const float square = Dot(v, v);
    if (!(square > most * most))
        return v;
    return v * (1.0f / Sqrt(square) * most);
}

Axes InWorld(const Axes& tensor, const Axes& axes)
{
    const auto dot = [](const float* a, const float* b) { return MulAdd(a[0], b[0], MulAdd(a[2], b[2], a[1] * b[1])); };
    float t[3][3], column[3][3], half[3][3]; // the tensor (from its upper half), the axes' columns, tensor * column
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            t[r][c] = r <= c ? tensor.row[r][c] : tensor.row[c][r], column[c][r] = axes.row[r][c];
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 3; r++)
            half[c][r] = dot(column[c], t[r]);
    const float xx = dot(half[0], column[0]), xy = dot(half[0], column[1]), xz = dot(half[0], column[2]);
    const float yy = dot(half[1], column[1]), yz = dot(half[1], column[2]), zz = dot(half[2], column[2]);
    return { { Point(xx, xy, xz), Point(xy, yy, yz), Point(xz, yz, zz) } };
}

// ---- checked against the game's own, each with the vectors and matrices where it has them ---------------------------
static Vector V1(PPCContext& ctx) { return { lift::VGet(ctx.v1) }; }
#define ROTATION_MODEL(space, address, ...)  \
    namespace space                          \
    {                                        \
    PHYSICS_BRANCHES                         \
    PHYSICS_MODEL(address, None, 0x0) __VA_ARGS__ \
    }
ROTATION_MODEL(sin_cos, 82743268, {
    float s, c;
    SinCos(float(ctx.f1.f64), s, c);
    lift::Store<float>(base, ctx.r4.u32, s);
    lift::Store<float>(base, ctx.r5.u32, c);
})
ROTATION_MODEL(about_axis, 825731C0, { About(V1(ctx), float(ctx.f1.f64)).store(base, ctx.r3.u32); })
ROTATION_MODEL(about_vector, 825732B8, { About(V1(ctx)).store(base, ctx.r3.u32); })
ROTATION_MODEL(turned_by_vector, 82573400, { (Axes::At(base, ctx.r4.u32) * About(V1(ctx))).store(base, ctx.r3.u32); })
ROTATION_MODEL(turned_in_place, 825734C0, { (Axes::At(base, ctx.r3.u32) * About(V1(ctx), float(ctx.f1.f64))).store(base, ctx.r3.u32); })
ROTATION_MODEL(turned, 82573570, { (Axes::At(base, ctx.r4.u32) * About(V1(ctx), float(ctx.f1.f64))).store(base, ctx.r3.u32); })
ROTATION_MODEL(orthogonal, 825741C0, {
    const Axes a = Orthogonal(Axes::At(base, ctx.r3.u32));
    for (uint32_t i = 0; i < 3; i++)
        lift::StoreV(base, ctx.r3.u32 + i * 16, a.row[i].v);
})
ROTATION_MODEL(limit_length, 82574270, {
    const Vector v{ lift::LoadV(base, ctx.r3.u32) };
    lift::StoreV(base, ctx.r3.u32, LimitLength(v, float(ctx.f1.f64)).v);
})
ROTATION_MODEL(in_world, 82675180, {
    InWorld(Axes::At(base, ctx.r5.u32), Axes::At(base, ctx.r3.u32 + 16)).store(base, ctx.r4.u32);
})
} // namespace physics

PHYSICS_REPLACE(82743268, physics::sin_cos)
PHYSICS_REPLACE(825731C0, physics::about_axis)
PHYSICS_REPLACE(825732B8, physics::about_vector)
PHYSICS_REPLACE(82573400, physics::turned_by_vector)
PHYSICS_REPLACE(825734C0, physics::turned_in_place)
PHYSICS_REPLACE(82573570, physics::turned)
PHYSICS_REPLACE(825741C0, physics::orthogonal)
PHYSICS_REPLACE(82574270, physics::limit_length)
PHYSICS_REPLACE(82675180, physics::in_world)
