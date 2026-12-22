// A wheel following the ground through a substep (the game's 82665208). Once a frame the game searches the world for the
// triangle under each wheel (82664CB0, not written out here); in between the wheel stays on that triangle's plane, a
// line from the top of its travel down to where it hangs, with the surface's own bumps added on top.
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

namespace physics::contact
{
PHYSICS_BRANCHES
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 368) {}
    PART(Out, turn, 96);
    PART(Out, top, 112);
    PART(Out, local, 144);
    PART(Out, bottom, 160);
    static constexpr uint32_t kRotation = 176; // Matrix
};

void Follow(Car car, uint32_t index)
{
    const Frame frame(car.base);
    PPCContext& ctx = *t_context;
    const Wheel wheel = car.wheel(index);
    Contact ground = wheel.contactData;
    IF (!wheel.touching)
        return; // (until the next search)

    // the line: from the wheel at the end of its travel to where it is now
    const float radius = wheel.castRadius;
    const auto place = [&](float spring, float cast, Out to)
    {
        frame.local.axis[0] = wheel.side;
        frame.local.axis[2] = wheel.placeForward;
        frame.local.axis[1] = (spring - wheel.radius) + cast;
        ctx.r4.u64 = to.at;
        ctx.r5.u64 = frame.local.at;
        CallGame(sub_826752F0, car.base, car.at + 0x10);
        return to.all;
    };
    const Vector top = place(wheel.travelBottom, radius, frame.top);
    const Vector bottom = place(wheel.spring, radius, frame.bottom);

    float bump = wheel.bump;
    const Vector normal = ground.normal, corner = ground.corner.position;
    float above = 0.0f, below, part = 0.0f; // the line's ends over the plane, and how far along it meets it
    bool on = false;
    IF (Dot(normal, car.up) >= 0.170000002f) // (not a wall)
    {
        below = ((Dot(bottom - corner, normal) - radius) - bump);
        IF (below < 0.0799999982f - bump)
        {
            above = ((Dot(top - corner, normal) - radius) - bump);
            IF (above >= -0.300000012f)
                on = true;
        }
    }
    const auto meets = [&] { return above > 0.0f && above - below > 0.0f ? above / (above - below) : 0.0f; };
    IF (!on)
    {
        wheel.touching = 0;
        return;
    }
    part = meets();
    const Vector hit = MulAdd(bottom - top, part, top);

    // the bumps come in from 1 to 2.3 m/s
    const float bySpeed = Ramp(Dot(car.velocity, car.velocity), 1.0f, 0.0f, 5.28999978f, 1.0f);
    const Surface surface = car.surfaces[ground.surface];
    const auto height = [&](Vector at)
    {
        lift::VSet(ctx.v1.u8, at.v);
        ctx.r4.u64 = surface.at;
        return CallGame(sub_82672898, car.base, car.surfaces.at);
    };
    const float bumpNow = height(hit) * bySpeed;
    IF (bump == bumpNow)
        on = !(part > 1.0f);
    else
    {
        const float raised = bumpNow - bump;
        below = raised + below;
        above = raised + above;
        on = below < 0.0f && above >= -0.300000012f;
        IF (on)
            part = above > 0.0f ? above / (above - below) : 0.0f;
    }
    IF (!on)
    {
        wheel.touching = 0;
        return;
    }

    wheel.bumpChange = bumpNow - wheel.bump;
    wheel.bump = bumpNow;
    wheel.spring = MulAdd(wheel.spring - wheel.travelBottom, part, wheel.travelBottom);
    wheel.bumpStopDepth = Select(above, 0.0f, -above); // the ground is past the end of the travel
    IF (Settings(car.base).smoothNormals != 0)
    {
        lift::VSet(ctx.v1.u8, hit.v);
        ctx.r4.u64 = ground.at;
        CallGame(sub_82575A60, car.base, wheel.at + Wheel::kGroundNormal);
    }
    else
        wheel.groundNormal = normal;

    CallGame(sub_826757A8, car.base, surface.at);
    IF (ctx.r3.u8 != 0)
    {
        // the bumps' slope, from their height a millimetre further on each way, tilts the normal by up to 0.6 rad
        const auto slope = [&](float x, float z)
        {
            const Vector on{ lift::vmx::FromW(0, std::bit_cast<uint32_t>(z), 0, std::bit_cast<uint32_t>(x)) };
            return MulSub(height(hit + on), bySpeed, bumpNow) * 1000.0f;
        };
        const float alongX = slope(0.00100000005f, 0.0f), alongZ = -slope(0.0f, 0.00100000005f);
        frame.turn.all = { lift::vmx::FromW(0, std::bit_cast<uint32_t>(alongX), 0, std::bit_cast<uint32_t>(alongZ)) };
        CallGame(sub_82574270, car.base, frame.turn.at, 0.600000024f);
        lift::VSet(ctx.v1.u8, frame.turn.all.v);
        CallGame(sub_825732B8, car.base, frame.at + Frame::kRotation);
        lift::VSet(ctx.v1.u8, wheel.groundNormal.v);
        ctx.r4.u64 = frame.at + Frame::kRotation;
        CallGame(sub_82572F48, car.base, wheel.at + Wheel::kGroundNormal);
    }
    wheel.touching = 1;
    ctx.r4.u64 = ground.at;
    CallGame(sub_82574CE0, car.base, wheel.contactData.at); // (onto itself: the search puts new ones there the same way)
}
PHYSICS_MODEL(82665208, None, 0x0)
{
    Follow(Car{ { base, ctx.r3.u32 } }, ctx.r4.u32);
}
} // namespace physics::contact

PHYSICS_REPLACE(82665208, physics::contact)
