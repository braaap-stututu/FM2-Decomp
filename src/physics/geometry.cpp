// Where each wheel is and which way it stands, from how far it is up its travel and the steering (the game's 8265DC68).
#include "physics/forces.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_826752F0); // a point of the car in the world
PPC_FUNC(sub_82675368); // a direction
PPC_FUNC(sub_82573570); // a matrix turned by an angle about an axis, into another
PPC_FUNC(sub_825734C0); // in place
PPC_FUNC(sub_82573630); // the same about a line, with a point carried along
PPC_FUNC(sub_82572F48); // vector times matrix

namespace physics::geometry
{
PHYSICS_BRANCHES
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 416) {}
    PART(Out, hub, 128);
    PART(Out, middle, 160);
    PART(Out, pinAxis, 192);
    PART(Out, pinPoint, 208);
    PART(Out, axle, 224);
    static constexpr uint32_t kAxes = 240; // Matrix: the axle, up, forward
    PART(Out, right, 240);
    PART(Out, up, 256);
    PART(Out, forward, 272);
    PART(Out, point, 288);
    PART(Out, direction, 304);
};

void Place(Car car, uint32_t index)
{
    const Frame frame(car.base);
    PPCContext& ctx = *t_context;
    const Wheel wheel = car.wheel(index);
    const auto toWorld = [&](PPCFunc* f, Out from, Out to)
    {
        ctx.r4.u64 = to.at;
        ctx.r5.u64 = from.at;
        CallGame(f, car.base, car.at + 0x10);
    };
    const auto at = [](Wheel w)
    {
        return Vector{ lift::vmx::FromW(0, std::bit_cast<uint32_t>(float(w.placeForward)), std::bit_cast<uint32_t>(float(w.spring)),
                                        std::bit_cast<uint32_t>(float(w.side))) };
    };
    const float outward = wheel.side < 0.0f ? -1.0f : 1.0f;
    const uint32_t axes = frame.at + Frame::kAxes;

    IF (wheel.armed == 1)
    {
        // the hub swings about the arm's inner end, and leans by the arm's slope
        const float rise = wheel.spring - wheel.armHeight;
        const float squared = MulSub(wheel.armLength, wheel.armLength, rise * rise);
        const float reach = Sqrt(Select(squared - 9.99999975e-05f, squared, 9.99999975e-05f)) * outward;
        frame.hub.axis[1] = wheel.spring;
        frame.hub.axis[2] = wheel.placeForward;
        frame.hub.axis[0] = (wheel.armSide + reach) - wheel.armOffset;
        toWorld(sub_826752F0, frame.hub, frame.hub);
        const float slope = Clamp(rise / reach, -1.53938043f, 1.53938043f);
        float gain = wheel.camberDown;
        IF (rise > 0.0f)
            gain = wheel.camberUp;
        lift::VSet(ctx.v1.u8, car.forward.v);
        ctx.r4.u64 = car.at + Car::kOrientation;
        CallGame(sub_82573570, car.base, axes, MulAdd(gain, slope, wheel.camber));
    }
    else
    {
        // a solid axle: it lies through both wheels
        static constexpr uint32_t kOther[4] = { 1, 0, 3, 2 };
        const Wheel other = car.wheel(kOther[wheel.index]);
        const Vector here = at(wheel), there = at(other);
        frame.direction.all = Normalize(here - there) * outward;
        toWorld(sub_82675368, frame.direction, frame.axle);
        const Vector axle = frame.axle.all, forward = car.forward;
        frame.right.all = axle;
        frame.forward.all = forward;
        frame.up.all = Cross(forward, axle);
        lift::VSet(ctx.v1.u8, forward.v);
        CallGame(sub_825734C0, car.base, axes, float(wheel.camber));
        frame.point.all = (here + there) * 0.5f;
        const float width = std::fabs(wheel.side - other.side);
        toWorld(sub_826752F0, frame.point, frame.middle);
        frame.hub.all = MulAdd(frame.axle.all, width * outward * 0.5f, frame.middle.all);
    }

    const Vector hub = frame.hub.all;
    IF (wheel.steers == 0)
    {
        wheel.hub = hub;
        wheel.hubShown = hub;
        lift::VSet(ctx.v1.u8, frame.up.all.v);
        ctx.r4.u64 = axes;
        CallGame(sub_82573570, car.base, wheel.at + Wheel::kAxes, float(wheel.toe));
        for (uint32_t i = 0; i < 48; i += 8)
            lift::Store<uint64_t>(car.base, wheel.at + Wheel::kAxesShown + i, lift::Load<uint64_t>(car.base, wheel.at + Wheel::kAxes + i));
        return;
    }
    // a steered wheel turns about its pin
    const float both = car.steerOffset + wheel.toe, most = car.steerWheelMost;
    const float angle = wheel.steer + both, shown = Clamp(wheel.steerShown + both, Lower(-most, most), Higher(-most, most));
    const auto turned = [&](Vector v, Out to)
    {
        lift::VSet(ctx.v1.u8, v.v);
        ctx.r4.u64 = axes;
        CallGame(sub_82572F48, car.base, to.at);
    };
    turned(wheel.pinAxis, frame.pinAxis);
    turned(wheel.pinPoint, frame.pinPoint);
    frame.pinPoint.all = frame.pinPoint.all + hub;
    const auto turn = [&](uint32_t axesTo, uint32_t hubTo, float by)
    {
        lift::VSet(ctx.v1.u8, hub.v);
        lift::VSet(ctx.v2.u8, frame.pinPoint.all.v);
        lift::VSet(ctx.v3.u8, frame.pinAxis.all.v);
        ctx.r4.u64 = hubTo;
        ctx.r5.u64 = axes;
        CallGame(sub_82573630, car.base, axesTo, by);
    };
    turn(wheel.at + Wheel::kAxes, wheel.at + 0xA0, angle);
    turn(wheel.at + Wheel::kAxesShown, wheel.at + 0xB0, shown);
}
PHYSICS_MODEL(8265DC68, None, 0x0)
{
    Place(Car{ { base, ctx.r3.u32 } }, ctx.r4.u32);
}
} // namespace physics::geometry

PHYSICS_REPLACE(8265DC68, physics::geometry)
