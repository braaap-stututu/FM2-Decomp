// The body when a car is set up (the game's 826564C0 for a new car, 82656340 for one already there): its weight and where that
// is, its inertia, its size, and the spheres it collides with. The game takes the weight for a solid box of the database's
// size, so a lighter car also turns more easily.
#include "physics/car_data.h"
#include "physics/forces.h"
#include "physics/rotation.h"

#include "ppc_recomp_shared.h"

namespace physics
{
// A mass: how much (100 kg), where, and its inertia about its own centre
struct Lump
{
    float mass = 0;
    Vector centre = Point(0.0f, 0.0f, 0.0f);
    Axes inertia{ { Point(0.0f, 0.0f, 0.0f), Point(0.0f, 0.0f, 0.0f), Point(0.0f, 0.0f, 0.0f) } };
};
// A solid box (82675A70)
static Lump Box(float kg, Vector centre, Vector size)
{
    constexpr float kTwelfth = 0.083333336f;
    const float mass = kg * 0.01f, x = size[0], y = size[1], z = size[2];
    const auto about = [&](float a, float b) { return MulAdd(a, a, b * b) * mass * kTwelfth; }; // by its size across the axis
    return { mass, centre, { { Point(about(y, z), 0.0f, 0.0f), Point(0.0f, about(x, z), 0.0f), Point(0.0f, 0.0f, about(x, y)) } } };
}
// Two as one (82675B20): about the centre of both, by the parallel axis theorem
static Lump Together(const Lump& a, const Lump& b)
{
    const float mass = b.mass + a.mass;
    const Vector centre = MulAdd(b.centre - a.centre, b.mass / mass, a.centre);
    const Vector ofA = a.centre - centre, ofB = b.centre - centre;
    const auto across = [&](int i, int j) { return -(b.mass * ofB[i] * ofB[j]) + -(a.mass * ofA[i] * ofA[j]); };
    const auto about = [&](int i, int j) { return MulAdd(ofB[i] * ofB[i] + ofB[j] * ofB[j], b.mass, (ofA[i] * ofA[i] + ofA[j] * ofA[j]) * a.mass); };
    const float xy = across(0, 1), xz = across(0, 2), yz = across(2, 1);
    const Vector moved[3] = { Point(about(1, 2), xy, xz), Point(xy, about(0, 2), yz), Point(xz, yz, about(0, 1)) };
    Lump both{ mass, centre };
    for (int i = 0; i < 3; i++)
        both.inertia.row[i] = moved[i] + (a.inertia.row[i] + b.inertia.row[i]);
    return both;
}

namespace spheres_box
{
PHYSICS_BRANCHES
// The box around the spheres
static void Fit(Car car)
{
    const uint32_t count = car.spheres;
    const Vector nothing = Point(0.0f, 0.0f, 0.0f);
    Vector lo = nothing, hi = nothing;
    for (uint32_t i = 0; i < count; i++)
    {
        const float radius = car.sphereRadius(i);
        const Vector centre = car.sphereCentre(i), size = Point(radius, radius, radius);
        const Vector from = centre - size, to = centre + size;
        IF (i == 0)
            lo = from, hi = to;
        else
        {
            lo = Point(Lower(lo[0], from[0]), Lower(lo[1], from[1]), Lower(lo[2], from[2]), lo[3]);
            hi = Point(Higher(hi[0], to[0]), Higher(hi[1], to[1]), Higher(hi[2], to[2]), hi[3]);
        }
    }
    car.spheresMiddle = (lo + hi) * 0.5f;
    car.spheresHalf = (hi - lo) * 0.5f;
}
PHYSICS_MODEL(8266F098, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3));
}
} // namespace spheres_box
void FitSpheresBox(Car car) { spheres_box::Fit(car); }

namespace body_fit
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 1024);
    const Vector origin = data.modelCentre; // the ground between the wheels, in the drawn car's axes
    // where the weight is: from the middle of the wheels, to the side and forward by the weight on them
    const float x = MulAdd(data.frontTrack + data.frontSpacers, data.leftWeight - 0.5f, origin[0]);
    const float y = data.centreHeight + origin[1];
    const float z = MulAdd(data.frontWeight - 0.5f, data.wheelbase, origin[2]);
    const Lump body = Together(Lump{}, Box(data.partsMass + data.massStock, Point(x, y, z), data.boxSize));
    car.mass = body.mass;
    car.perMass = 1.0f / body.mass;
    for (uint32_t i = 0; i < 3; i++)
        lift::StoreV(car.base, car.at + Car::kInertia + i * 0x10, body.inertia.row[i].v);
    t_context->r4.u64 = car.at + Car::kInertia;
    CallGame(sub_82573038, car.base, car.at + Car::kInverseInertia); // its inverse
    TurnInertia(car);
    const Vector centre = body.centre;
    car.modelOffset = -centre;

    const Vector least = data.boundsLeast + origin, most = data.boundsMost + origin;
    const Vector half = (most - least) * 0.5f, middle = (most + least) * 0.5f - centre;
    car.halfSize = half;
    car.middlePoint = middle;
    car.reach = Length(Point(std::fabs(middle[0]) + half[0], std::fabs(middle[1]) + half[1], std::fabs(middle[2]) + half[2]));
    car.spheres = data.spheres;
    for (uint32_t i = 0; i < data.spheres; i++)
    {
        const CarData::Sphere sphere = data.sphere(i);
        car.setSphere(i, data.spheresGrow * sphere.radius, sphere.centre * data.spheresScale + data.spheresOffset + origin - centre);
    }
    spheres_box::Fit(car);
    car.material = data.material;
}
PHYSICS_MODEL(82656340, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace body_fit

namespace new_body
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    car.isCar = 1;
    for (uint32_t i = 0; i < 0x150; i += 4) // (its place, its speed and all: the world gives it those)
        lift::Store<uint32_t>(car.base, car.at + 0x10 + i, 0);
    Axes{ { Point(1.0f, 0.0f, 0.0f), Point(0.0f, 1.0f, 0.0f), Point(0.0f, 0.0f, 1.0f) } }.store(car.base, car.at + Car::kOrientation);
    body_fit::Fit(car, data);
    car.pushed[0] = car.pushed[1] = car.pushed[2] = 0.0f;
    car.fixed = 0;
    car.elsewhere = 0;
    car.simulated = 0;
}
PHYSICS_MODEL(826564C0, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace new_body
void FitBody(Car car, CarData data) { body_fit::Fit(car, data); }
void FitNewBody(Car car, CarData data) { new_body::Fit(car, data); }
} // namespace physics

PHYSICS_REPLACE(8266F098, physics::spheres_box)
PHYSICS_REPLACE(82656340, physics::body_fit)
PHYSICS_REPLACE(826564C0, physics::new_body)
