// The ground under a wheel. Once a frame the game gives each wheel the triangles near it, and the search (82664CB0) picks
// the one it stands on; through the substeps the wheel follows that triangle's plane (82665208). Both go along a line from
// the end of the wheel's travel to where the wheel is, with the surface's own bumps added on top of the plane.
#include "physics/forces.h"
#include "physics/ground.h"
#include "physics/rotation.h"


namespace physics
{
namespace contact
{
constexpr float kLowest = -0.3f, kHighest = 0.08f; // m: how far the ground may be past the travel's ends
constexpr float kSteepest = 0.17f;                          // of up: less is a wall (80 degrees)

// A point on the wheel's line in the world: the wheel this far up its travel, with the search's radius for its own
static Vector OnLine(Car car, Wheel wheel, float spring)
{
    return car.toWorld(Point(wheel.side, (spring - wheel.radius) + wheel.castRadius, wheel.placeForward));
}
// How far a point is over a triangle's plane with the wheel standing on it
static float Over(Vector point, Contact ground, Wheel wheel, float bump)
{
    return (Dot(point - ground.corner(0).position, ground.normal) - wheel.castRadius) - bump;
}

// The surface's bumps at a point, m: from none at 1 m/s to all of them at 2.3
struct Bumps
{
    Car car;
    Surface surface;
    float bySpeed;
    Bumps(Car car, Contact ground)
        : car(car), surface(car.surfaces[ground.surface]),
          bySpeed(Ramp(Dot(car.velocity, car.velocity), 1.0f, 0.0f, 5.29f, 1.0f))
    {
    }
    float at(Vector point) const
    {
        return surface_bumps::Height(car.surfaces, surface, point);
    }
};

// Puts the wheel on the ground: the spring `part` of the way from the end of its travel to where it was, and the normal,
// tilted by the bumps' slope
static void Stand(Car car, Wheel wheel, Contact ground, Vector hit, float part, float above, float bump, const Bumps& bumps)
{
    wheel.bump = bump;
    wheel.spring = MulAdd(wheel.spring - wheel.travelBottom, part, wheel.travelBottom);
    wheel.bumpStopDepth = Select(above, 0.0f, -above); // the ground is past the end of the travel
    if (Settings(car.base).UseVertexNormals != 0)
        wheel.groundNormal = triangle::SmoothNormal(ground, hit);
    else
        wheel.groundNormal = ground.normal;

    if (!surface_bumps::Any(bumps.surface))
        return;
    // the slope from the height a millimetre further on each way; it tilts the normal by up to 0.6 rad
    const auto slope = [&](float x, float z)
    {
        const Vector on = Point(x, 0.0f, z);
        return MulSub(bumps.at(hit + on), bumps.bySpeed, bump) * 1e3f;
    };
    const float alongX = slope(0.001f, 0.0f), alongZ = -slope(0.0f, 0.001f);
    const Vector turn = LimitLength(Point(alongZ, 0.0f, alongX), 0.6f);
    wheel.groundNormal = Turn(wheel.groundNormal, About(turn));
}
PHYSICS_BRANCHES
// Stays on the triangle it has, or leaves the ground until the next search
void Follow(Car car, uint32_t index)
{
    const StackFrame frame(car.base, 368);
    const Wheel wheel = car.wheel(index);
    const Contact ground = wheel.contactData;
    IF (!wheel.touching)
        return;
    const Vector top = OnLine(car, wheel, wheel.travelBottom);
    const Vector bottom = OnLine(car, wheel, wheel.spring);
    const float was = wheel.bump;
    float above = 0.0f, below = 0.0f, part = 0.0f;
    bool on = false;
    IF (Dot(ground.normal, car.up) >= kSteepest)
    {
        below = Over(bottom, ground, wheel, was);
        IF (below < kHighest - was)
        {
            above = Over(top, ground, wheel, was);
            on = above >= kLowest;
        }
    }
    IF (!on)
    {
        wheel.touching = 0;
        return;
    }
    const auto meets = [&] { return above > 0.0f && above - below > 0.0f ? above / (above - below) : 0.0f; };
    part = meets();
    const Vector hit = MulAdd(bottom - top, part, top);
    const Bumps bumps(car, ground);
    const float bump = bumps.at(hit) * bumps.bySpeed;
    IF (was == bump)
        on = !(part > 1.0f);
    else
    {
        const float raised = bump - was;
        below = raised + below;
        above = raised + above;
        on = below < 0.0f && above >= kLowest;
        IF (on)
            part = above > 0.0f ? above / (above - below) : 0.0f;
    }
    IF (!on)
    {
        wheel.touching = 0;
        return;
    }
    wheel.bumpChange = bump - was;
    Stand(car, wheel, ground, hit, part, above, bump, bumps);
    wheel.touching = 1;
    triangle::Copy(wheel.contactData, ground); // (onto itself)
}
PHYSICS_MODEL(82665208, None, 0x0)
{
    Follow(Arg<Car>(base, ctx.r3), ctx.r4.u32);
}
} // namespace contact

namespace ground_search
{
PHYSICS_BRANCHES
using namespace contact;
// Of `count` triangles (pointers from `list`), the one the line meets first. held: put the wheel on the ground even if it
// is past its travel (a car being placed)
static void Find(Car car, uint32_t list, uint32_t count, uint32_t index, bool held)
{
    const StackFrame frame(car.base, 480);
    const Wheel wheel = car.wheel(index);
    wheel.touching = 0;
    const Vector top = OnLine(car, wheel, wheel.travelBottom);
    const Vector bottom = OnLine(car, wheel, wheel.spring);
    const float was = wheel.bump;

    Contact best{ { car.base, 0 } };
    Vector hit{};
    float above = 0.0f, below = 0.0f, part = 2.0f;
    for (uint32_t i = 0; i < count; i++)
    {
        const Contact ground{ { car.base, lift::Load<uint32_t>(car.base, list + i * 4) } };
        IF (Dot(ground.normal, car.up) < kSteepest)
            continue;
        const float under = Over(bottom, ground, wheel, was);
        IF (!(under < kHighest - was))
            continue;
        const float over = Over(top, ground, wheel, was);
        IF (over < kLowest)
            continue;
        const float along = over > 0.0f && over - under > 0.0f ? over / (over - under) : 0.0f;
        IF (!(along < part))
            continue;
        const Vector point = MulAdd(bottom - top, along, top);
        IF (triangle::Within(ground, point, wheel.castRadius))
            best = ground, hit = point, part = along, above = over, below = under;
    }
    IF (best.at == 0)
        return;

    const Bumps bumps(car, best);
    const float bump = bumps.at(hit) * bumps.bySpeed;
    IF (was == bump)
    {
        IF (part > 1.0f && !held)
            return;
    }
    else
    {
        const float raised = bump - was;
        below = raised + below;
        const float over = raised + above;
        IF (!(below < 0.0f && !(over < kLowest)) && !held)
            return;
        above = over;
        const float length = above - below;
        part = above > 0.0f && std::fabs(length) > 0.0001f ? above / length : 0.0f;
    }
    wheel.touching = 1;
    triangle::Copy(wheel.contactData, best);
    IF (held)
        part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
    Stand(car, wheel, best, hit, part, above, bump, bumps);
}
PHYSICS_MODEL(82664CB0, None, 0x0)
{
    Find(Arg<Car>(base, ctx.r3), ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 != 0);
}
} // namespace ground_search
void FindGround(Car car, uint32_t list, uint32_t count, uint32_t wheel, bool held) { ground_search::Find(car, list, count, wheel, held); }
} // namespace physics

PHYSICS_REPLACE(82665208, physics::contact)
PHYSICS_REPLACE(82664CB0, physics::ground_search)
