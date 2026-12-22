// The ground under a wheel. Once a frame the game gives each wheel the triangles near it, and the search (82664CB0) picks
// the one it stands on; through the substeps the wheel follows that triangle's plane (82665208). Both go along a line from
// the end of the wheel's travel to where the wheel is, with the surface's own bumps added on top of the plane.
#include "physics/forces.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_826752F0); // a point of the car in the world
PPC_FUNC(sub_82672898); // how high a surface's bumps are at a point (m)
PPC_FUNC(sub_826757A8); // whether a surface has any
PPC_FUNC(sub_82575A60); // the normal at a point, between the triangle's corners' normals
PPC_FUNC(sub_82574270); // holds a vector to a length
PPC_FUNC(sub_825732B8); // the rotation of a vector (its length the angle)
PPC_FUNC(sub_82572F48); // vector times matrix
PPC_FUNC(sub_82574CE0); // copies a Contact
PPC_FUNC(sub_82575FC0); // whether a point is within a radius of a triangle, seen along its normal

namespace physics
{
namespace contact
{
// The two functions' frames have the same things in other places
struct Frame : StackFrame
{
    Out turn, top, local, bottom;
    uint32_t rotation; // Matrix
    Frame(uint8_t* base, uint32_t size, uint32_t turn, uint32_t top, uint32_t local, uint32_t bottom, uint32_t rotation)
        : StackFrame(base, size), turn{ { base, at + turn } }, top{ { base, at + top } }, local{ { base, at + local } },
          bottom{ { base, at + bottom } }, rotation(at + rotation)
    {
    }
};
constexpr float kLowest = -0.300000012f, kHighest = 0.0799999982f; // m: how far the ground may be past the travel's ends
constexpr float kSteepest = 0.170000002f;                          // of up: less is a wall (80 degrees)

// A point on the wheel's line in the world: the wheel this far up its travel, with the search's radius for its own
static Vector OnLine(Car car, Wheel wheel, float spring, const Frame& frame, Out to)
{
    frame.local.axis[0] = wheel.side;
    frame.local.axis[2] = wheel.placeForward;
    frame.local.axis[1] = (spring - wheel.radius) + wheel.castRadius;
    t_context->r4.u64 = to.at;
    t_context->r5.u64 = frame.local.at;
    CallGame(sub_826752F0, car.base, car.at + 0x10);
    return to.all;
}
// How far a point is over a triangle's plane with the wheel standing on it
static float Over(Vector point, Contact ground, Wheel wheel, float bump)
{
    return (Dot(point - ground.corner.position, ground.normal) - wheel.castRadius) - bump;
}

// The surface's bumps at a point, m: from none at 1 m/s to all of them at 2.3
struct Bumps
{
    Car car;
    Surface surface;
    float bySpeed;
    Bumps(Car car, Contact ground)
        : car(car), surface(car.surfaces[ground.surface]),
          bySpeed(Ramp(Dot(car.velocity, car.velocity), 1.0f, 0.0f, 5.28999978f, 1.0f))
    {
    }
    float at(Vector point) const
    {
        lift::VSet(t_context->v1.u8, point.v);
        t_context->r4.u64 = surface.at;
        return CallGame(sub_82672898, car.base, car.surfaces.at);
    }
};

// Puts the wheel on the ground: the spring `part` of the way from the end of its travel to where it was, and the normal,
// tilted by the bumps' slope
static void Stand(Car car, Wheel wheel, Contact ground, Vector hit, float part, float above, float bump, const Bumps& bumps, const Frame& frame)
{
    PPCContext& ctx = *t_context;
    wheel.bump = bump;
    wheel.spring = MulAdd(wheel.spring - wheel.travelBottom, part, wheel.travelBottom);
    wheel.bumpStopDepth = Select(above, 0.0f, -above); // the ground is past the end of the travel
    if (Settings(car.base).UseVertexNormals != 0)
    {
        lift::VSet(ctx.v1.u8, hit.v);
        ctx.r4.u64 = ground.at;
        CallGame(sub_82575A60, car.base, wheel.at + Wheel::kGroundNormal);
    }
    else
        wheel.groundNormal = ground.normal;

    CallGame(sub_826757A8, car.base, bumps.surface.at);
    if (ctx.r3.u8 == 0)
        return;
    // the slope from the height a millimetre further on each way; it tilts the normal by up to 0.6 rad
    const auto slope = [&](float x, float z)
    {
        const Vector on{ lift::vmx::FromW(0, std::bit_cast<uint32_t>(z), 0, std::bit_cast<uint32_t>(x)) };
        return MulSub(bumps.at(hit + on), bumps.bySpeed, bump) * 1000.0f;
    };
    const float alongX = slope(0.00100000005f, 0.0f), alongZ = -slope(0.0f, 0.00100000005f);
    frame.turn.all = { lift::vmx::FromW(0, std::bit_cast<uint32_t>(alongX), 0, std::bit_cast<uint32_t>(alongZ)) };
    CallGame(sub_82574270, car.base, frame.turn.at, 0.600000024f);
    lift::VSet(ctx.v1.u8, frame.turn.all.v);
    CallGame(sub_825732B8, car.base, frame.rotation);
    lift::VSet(ctx.v1.u8, wheel.groundNormal.v);
    ctx.r4.u64 = frame.rotation;
    CallGame(sub_82572F48, car.base, wheel.at + Wheel::kGroundNormal);
}
static void Copy(Wheel wheel, Contact ground)
{
    t_context->r4.u64 = ground.at;
    CallGame(sub_82574CE0, wheel.base, wheel.contactData.at);
}

PHYSICS_BRANCHES
// Stays on the triangle it has, or leaves the ground until the next search
void Follow(Car car, uint32_t index)
{
    const Frame frame(car.base, 368, 96, 112, 144, 160, 176);
    const Wheel wheel = car.wheel(index);
    const Contact ground = wheel.contactData;
    IF (!wheel.touching)
        return;
    const Vector top = OnLine(car, wheel, wheel.travelBottom, frame, frame.top);
    const Vector bottom = OnLine(car, wheel, wheel.spring, frame, frame.bottom);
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
    Stand(car, wheel, ground, hit, part, above, bump, bumps, frame);
    wheel.touching = 1;
    Copy(wheel, ground); // (onto itself)
}
PHYSICS_MODEL(82665208, None, 0x0)
{
    Follow(Car{ { base, ctx.r3.u32 } }, ctx.r4.u32);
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
    const Frame frame(car.base, 480, 128, 176, 144, 208, 224);
    const Wheel wheel = car.wheel(index);
    wheel.touching = 0;
    const Vector top = OnLine(car, wheel, wheel.travelBottom, frame, frame.top);
    const Vector bottom = OnLine(car, wheel, wheel.spring, frame, frame.bottom);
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
        lift::VSet(t_context->v1.u8, point.v);
        CallGame(sub_82575FC0, car.base, ground.at, float(wheel.castRadius));
        IF (t_context->r3.u32 != 0)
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
        part = above > 0.0f && std::fabs(length) > 9.99999975e-05f ? above / length : 0.0f;
    }
    wheel.touching = 1;
    Copy(wheel, best);
    IF (held)
        part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
    Stand(car, wheel, best, hit, part, above, bump, bumps, frame);
}
PHYSICS_MODEL(82664CB0, None, 0x0)
{
    Find(Car{ { base, ctx.r3.u32 } }, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 != 0);
}
} // namespace ground_search
} // namespace physics

PHYSICS_REPLACE(82665208, physics::contact)
PHYSICS_REPLACE(82664CB0, physics::ground_search)
