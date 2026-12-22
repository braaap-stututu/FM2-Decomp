// Every force on the car, added up (the game's 8266A7D0): gravity, the air, then each wheel's suspension and tyre, and at
// a standstill the force that holds a parked car.
#include "physics/forces.h"

namespace physics
{
// The grips a tyre's tables are scaled by. The game takes them from the first wheel's tyre, and complains when the four differ
static float SideGrip(Car car) { return car.wheel(0).tyre.sideGrip; }
static float BrakeGrip(Car car)
{
    const float abs = car.absFitted == 0 ? float(Settings(car.base).brakeGripWithoutAbs) : 1.0f;
    return car.brakeGripScale * car.wheel(0).tyre.brakeGrip * abs;
}

// ---- the anti-roll bars -----------------------------------------------------------------------------------------
namespace anti_roll
{
PHYSICS_BRANCHES
// A bar pushes the two wheels of an axle towards the same height
static void Bar(Car car, AntiRollBar bar)
{
    float health = 1.0f;
    IF (car.assistPreset == 0)
        health = (bar.right.damperHealth + bar.left.damperHealth) * 0.5f;
    const Wheel left = bar.left, right = bar.right;
    const float apart = left.spring - right.spring;
    const Vector leftVelocity = PointVelocity(car, left.contactPoint - car.position);
    const Vector rightVelocity = PointVelocity(car, right.contactPoint - car.position);

    const float force = bar.rate * apart;
    left.antiRollForce = force + left.antiRollForce;
    right.antiRollForce = right.antiRollForce - force;
    const float damping = -(bar.damping * Dot(leftVelocity - rightVelocity, car.up) * health);
    left.antiRollDamping = left.antiRollDamping + damping;
    right.antiRollDamping = right.antiRollDamping - damping;
}
static void Bars(Car car)
{
    for (uint32_t i = 0; i < 4; i++)
    {
        car.wheel(i).antiRollDamping = 0.0f;
        car.wheel(i).antiRollForce = 0.0f;
    }
    Bar(car, car.frontBar);
    Bar(car, car.rearBar);
}
PHYSICS_MODEL(82665F90, None, 0x0)
{
    Bars(Car{ { base, ctx.r3.u32 } });
}
} // namespace anti_roll

// ---- a wheel's tyre force on the car ----------------------------------------------------------------------------
namespace wheel_force
{
PHYSICS_BRANCHES
// A wheel off the ground gives nothing and has no slip, now or in the slips' short histories
static void Clear(Wheel wheel)
{
    wheel.peakForward = 0.0f;
    wheel.peakSide = 0.0f;
    wheel.forceValid = 0;
    for (uint32_t at = 0x1BC; at < 0x264; at += 4) // forceForward, forceSide and the slips, six values each
        lift::Store<float>(wheel.base, wheel.at + at, 0.0f);
    wheel.slideSide = 0.0f;
    wheel.groundSpeed = 0.0f;
    wheel.slideForward = 0.0f;
}

static void Force(Car car, Out force, Out torque, Wheel wheel)
{
    IF (!wheel.touching)
    {
        Clear(wheel);
        force.none();
        torque.none();
        return;
    }
    const Vector normal = wheel.groundNormal;
    const Surface surface = car.surfaces[wheel.contactData.surface];
    const float load = wheel.aeroLoad + wheel.suspensionLoad;

    // the ground under the wheel, from the centre of mass, and how the hub moves over it
    const Vector arm = (wheel.contactPoint - wheel.down * wheel.radius) - car.position;
    const Vector velocity = Across(PointVelocity(car, arm), normal);
    const Vector sideways = Normalize(Across(wheel.axle, normal)), ahead = Cross(sideways, normal);
    const float forwardSpeed = Dot(velocity, ahead), sideSpeed = Dot(velocity, sideways);
    const float sliding = Dot(velocity - ahead * (wheel.spin * wheel.radius), ahead);

    // a wheel turning faster than it rolls is driving, slower braking: each has a grip of its own
    float grip;
    IF (wheel.spin * sliding < 0.0f)
        grip = car.driveGrip;
    else
        grip = BrakeGrip(car);
    wheel.gripForwardScale = grip;
    const StackFrame frame(car.base, 352);
    const ForceOut forwardForce{ { car.base, frame.at + 80 } }, sideForce{ { car.base, frame.at + 84 } };
    tyre_force::Compute(car, wheel, forwardForce, sideForce, load, forwardSpeed, sideSpeed, sliding);
    wheel.ahead = ahead;
    wheel.sideways = sideways;

    // the drag of the surface, on a load halfway between the wheel's and a quarter of the car, from nothing at a
    // standstill to all of it at 4 m/s
    const float dragLoad = MulAdd(MulSub(car.mass * kGravity, 0.25f, load), 0.5f, load);
    const float forwardGrip = wheel.gripAll * wheel.gripForwardScale, sideGrip = SideGrip(car) * wheel.gripAll;
    const auto drag = [&](float speed, float slow, float fast, float gripped)
    {
        const float size = std::fabs(speed);
        const float share = Ramp(size, surface.dragSpeedSlow, slow, surface.dragSpeedFast, fast) * Ramp(size, 0.0f, 0.0f, 4.0f, 1.0f);
        return -(share * (speed < 0.0f ? -1.0f : 1.0f) * dragLoad * gripped);
    };
    const float forwardDrag = drag(forwardSpeed, surface.dragForwardSlow, surface.dragForwardFast, forwardGrip);
    const float sideDrag = drag(sideSpeed, surface.dragSideSlow, surface.dragSideFast, sideGrip);
    force.all = MulAdd(ahead, forwardDrag + forwardForce.value, sideways * (sideDrag + sideForce.value));

    // the torque leaves these two grips out: raising them pushes the car harder but doesn't roll or turn it more
    const float turnForward = MulAdd(surface.dragTurns, forwardDrag, forwardForce.value) / forwardGrip;
    const float turnSide = MulAdd(surface.dragTurns, sideDrag, sideForce.value) / sideGrip;
    torque.all = Cross(arm, MulAdd(ahead, turnForward, sideways * turnSide));
    wheel.yawTorque = Dot(torque.all, car.up);
}
PHYSICS_MODEL(826688D0, None, 0x0)
{
    Force(Car{ { base, ctx.r3.u32 } }, Out{ { base, ctx.r4.u32 } }, Out{ { base, ctx.r5.u32 } }, Wheel{ { base, ctx.r6.u32 } });
}
} // namespace wheel_force

// ---- the limit on the tyres' yaw torque -------------------------------------------------------------------------
namespace yaw_limit
{
PHYSICS_BRANCHES
// The car's own factor and limit come in from 10 to 20 m/s; below, the limit is ten times as high and the factor 1
static void Limit(Car car, Out torque)
{
    const Vector up = car.up;
    const float speedSquared = Dot(car.velocity, car.velocity);
    const float yaw = Dot(torque.all, up);
    const float fast = Select(speedSquared - 400.0f, 1.0f, (speedSquared - 100.0f) / (400.0f - 100.0f));
    const float atSpeed = Select(100.0f - speedSquared, 0.0f, fast);
    const float turning = Dot(car.angularVelocity, up);
    car.yawTorque = yaw;
    float factor, limit;
    IF ((yaw > 0.0f) == (turning > 0.0f))
    {
        limit = car.yawMost;
        factor = car.yawFactor;
    }
    else
    {
        limit = car.yawMostAgainst;
        factor = car.yawFactorAgainst;
    }
    const float slowLimit = limit * 10.0f;
    const float wanted = MulAdd(factor - 1.0f, atSpeed, 1.0f) * yaw;
    const float most = MulAdd(limit - slowLimit, atSpeed, slowLimit);
    torque.all = MulAdd(up, Clamp(wanted, Lower(-most, most), Higher(-most, most)) - yaw, torque.all);
}
PHYSICS_MODEL(8265E918, None, 0x0)
{
    Limit(Car{ { base, ctx.r3.u32 } }, Out{ { base, ctx.r4.u32 } });
}
} // namespace yaw_limit

// ---- holding a parked car ---------------------------------------------------------------------------------------
namespace parked
{
PHYSICS_BRANCHES
static float Sign(float v) { return v < 0.0f ? -1.0f : 1.0f; }

// The tyres' force comes from slip, so on it alone a parked car would creep down a slope. Almost standing still, the
// car gets the force that stops it within the step, as far as the grip goes: sideways, and with the brakes on also
// forward.
static void Hold(Car car, Out force, Out torque, Vector others, float dt)
{
    constexpr float kPerGravity = 0.101971619f;
    force.none();
    torque.none();
    IF (Dot(car.velocity, car.velocity) > 4.0f)
        return;
    IF (Dot(car.angularVelocity, car.angularVelocity) > 0.0900000036f)
        return;
    IF (car.wheelsTouching() != 4)
        return;
    IF (lift::Load<float>(car.base, car.at + 0x34) < 0.699999988f) // up's y: steeper than 45 degrees
        return;
    IF (car.throttle != 0 && car.clutchMode != 8)
        return;
    IF (car.clutchMode != 8 && std::abs(int(car.steering)) > 20 && int(car.brakePedal) < int(car.throttle) + 50
        && (car.buttons & 0x80) == 0 && Dot(car.velocity, car.velocity) > 1.0f)
        return;

    const auto loadOf = [](Wheel wheel)
    {
        const float load = wheel.aeroLoad + wheel.suspensionLoad;
        return Select(-load, 0.0f, load);
    };
    float total = 0.0f, gripping = 0.0f;
    Vector arms[4] = {};
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float load = loadOf(wheel);
        arms[i] = (wheel.contactPoint - wheel.down * wheel.radius) - car.position;
        total = load + total;
        gripping = MulAdd(car.surfaces[wheel.contactData.surface].grip, load, gripping);
        IF (std::fabs(wheel.slideSide) > 2.0f || std::fabs(wheel.groundSpeed) > 2.0f || std::fabs(wheel.slideForward) > 2.0f)
            return;
    }
    IF (total <= 0.0f)
        return;
    const float perTotal = 1.0f / total;
    const float grip = SideGrip(car) * (perTotal * gripping); // g
    const float most = AtMost(total / (car.mass * kGravity), 1.0f) * grip;

    const auto hold = [&](Vector axis, auto gripOf)
    {
        const float pushed = car.perMass * Dot(others, axis); // m/s^2, by everything else
        const float speed = Dot(car.velocity, axis);
        IF (std::fabs(pushed * kPerGravity) >= grip)
            return false; // more than the tyres hold
        IF (std::fabs(speed) >= 0.0500000007f && Sign(speed) != Sign(MulAdd(pushed, dt, speed)))
            return false; // the other forces stop it by themselves
        const float perStep = 1.0f / dt;
        float needed;
        IF (std::fabs(speed) * perStep <= most * kGravity)
            needed = -(speed * perStep) - pushed;
        else
            needed = (most - std::fabs(pushed * kPerGravity)) * -Sign(speed) * kGravity;
        const Vector push = axis * (needed * car.mass);
        force.add(push);
        for (uint32_t i = 0; i < 4; i++)
            torque.add(Cross(arms[i], push * (perTotal * loadOf(car.wheel(i)) / gripOf(car))));
        return true;
    };
    hold(car.right, SideGrip);
    IF (car.brakePedal > 100 || (car.buttons & 0x80) != 0)
        hold(car.forward, BrakeGrip);
}
PHYSICS_MODEL(82665690, None, 0x0)
{
    Hold(Car{ { base, ctx.r3.u32 } }, Out{ { base, ctx.r4.u32 } }, Out{ { base, ctx.r5.u32 } }, Out{ { base, ctx.r6.u32 } }.all,
         float(ctx.f1.f64));
}
} // namespace parked

// ---- all of them ------------------------------------------------------------------------------------------------
namespace forces
{
PHYSICS_BRANCHES
// The game's own frame, for the results' places (Out)
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 304) {}
    PART(Out, tyreTorque, 80);
    PART(Out, springForce, 96);
    PART(Out, springTorque, 112);
    PART(Out, tyreForce, 128);
    PART(Out, wheelTorque, 144);
    PART(Out, airForce, 160);
    PART(Out, holdForce, 176);
    PART(Out, airTorque, 192);
    PART(Out, holdTorque, 208);
};

void Sum(Car car, Out force, Out torque, float dt)
{
    const Frame frame(car.base);
    force.none();
    torque.none();
    frame.tyreTorque.none();

    // gravity, which the game can turn up for a car that leaves the ground
    const Settings settings(car.base);
    const uint32_t touching = car.wheelsTouching();
    float flying = settings.gravityFlying;
    IF (touching != 0)
        flying = 1.0f;
    const float off = MulAdd(float(4 - touching), settings.gravityPerWheelOff - 1.0f, 1.0f);
    const float gravity = ((((settings.gravity - 1.0f) + (off - 1.0f)) + (flying - 1.0f)) + 1.0f) * kGravity;
    force.axis[1] = SubMul(force.axis[1], gravity, car.mass);

    aero::Force(car, frame.airForce, frame.airTorque);
    force.add(frame.airForce.all);
    torque.add(frame.airTorque.all);

    anti_roll::Bars(car);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        suspension::Force(car, frame.springForce, frame.springTorque, wheel);
        force.add(frame.springForce.all);
        torque.add(frame.springTorque.all);
        wheel_force::Force(car, frame.tyreForce, frame.wheelTorque, wheel);
        force.add(frame.tyreForce.all);
        frame.tyreTorque.add(frame.wheelTorque.all);
    }
    yaw_limit::Limit(car, frame.tyreTorque);
    torque.add(frame.tyreTorque.all);

    parked::Hold(car, frame.holdForce, frame.holdTorque, force.all, dt);
    force.add(frame.holdForce.all);
    torque.add(frame.holdTorque.all);
}
PHYSICS_MODEL(8266A7D0, None, 0x0)
{
    Sum(Car{ { base, ctx.r3.u32 } }, Out{ { base, ctx.r4.u32 } }, Out{ { base, ctx.r5.u32 } }, float(ctx.f1.f64));
}
} // namespace forces
} // namespace physics

PHYSICS_REPLACE(82665F90, physics::anti_roll)
PHYSICS_REPLACE(826688D0, physics::wheel_force)
PHYSICS_REPLACE(8265E918, physics::yaw_limit)
PHYSICS_REPLACE(82665690, physics::parked)
PHYSICS_REPLACE(8266A7D0, physics::forces)
