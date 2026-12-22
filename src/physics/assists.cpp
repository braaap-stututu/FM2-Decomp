// The driver assists: stability control (82668628, its brakes 82664B28), ABS and traction control (8266A198), and the
// engine speed the wheels give (826669B0).
#include "physics/forces.h"

namespace physics
{
// ---- the brakes stability control pulls -------------------------------------------------------------------------
namespace stability_brakes
{
PHYSICS_BRANCHES
// Adds `amount` of brake to both wheels on one side and takes half of it off the other side
static void Apply(Car car, bool swapSides, bool other, float amount)
{
    amount = Clamp(amount, 0.0f, 1.0f);
    // wheels 0 and 3 are on one side of the car, 1 and 2 on the other
    Wheel front = car.wheel(1), rear = car.wheel(2), freeFront = car.wheel(0), freeRear = car.wheel(3);
    IF (swapSides != other)
    {
        std::swap(front, freeFront);
        std::swap(rear, freeRear);
    }
    front.brake = AtMost(amount + front.brake, 1.0f);
    rear.brake = AtMost(rear.brake + amount, 1.0f);
    freeFront.brake = AtLeast(freeFront.brake - amount * 0.5f, 0.0f);
    freeRear.brake = AtLeast(freeRear.brake - amount * 0.5f, 0.0f);
}
PHYSICS_MODEL(82664B28, None, 0x0)
{
    Apply(Car{ { base, ctx.r3.u32 } }, ctx.r4.s32 != 0, ctx.r5.s32 != 0, float(ctx.f1.f64));
}
} // namespace stability_brakes

// ---- stability control ------------------------------------------------------------------------------------------
namespace stability
{
PHYSICS_BRANCHES
// Brakes one side of the car when the rear tyres' slip angle says it is coming round
static void Control(Car car)
{
    const Settings settings(car.base);
    car.stabilityActing = 0;
    IF (car.stabilityFitted == 0)
        return;
    const Vector velocity = car.velocity;
    IF (Dot(velocity, velocity) < settings.StabilityManageSpeed * settings.StabilityManageSpeed * kMphSquared)
        return;
    IF (Dot(velocity, car.forward) < 0.0f)
        return;
    float from = 1.0f, full = 2.0f;
    IF (car.isAI == 0)
    {
        from = car.stabilityAngle;
        full = car.stabilityAngleFull;
    }
    const float angle = (car.wheel(3).slipSideMean + car.wheel(2).slipSideMean) * 0.5f;
    IF (std::fabs(angle) < from)
        return;
    const float lo = Lower(from, full), hi = Higher(from, full);
    const float size = std::fabs(angle);
    const float amount = Select(lo - size, 0.0f, Select(size - hi, 1.0f, (size - lo) / (hi - lo)));
    stability_brakes::Apply(car, false, angle > 0.0f, amount);
    car.stabilityActing = 1;
}
PHYSICS_MODEL(82668628, None, 0x0)
{
    Control(Car{ { base, ctx.r3.u32 } });
}
} // namespace stability

// ---- the engine speed the driven wheels give --------------------------------------------------------------------
namespace engine_from_wheels
{
PHYSICS_BRANCHES
// The gearbox turns with the driven wheels, by their mean, and the engine with the gearbox unless the clutch slips
void Update(Car car)
{
    const float axle = car.driveWheel(1).spin + car.driveWheel(0).spin;
    float turning;
    IF (car.driven == 2)
        turning = MulAdd((car.driveWheel(3).spin + car.driveWheel(2).spin) * car.rearDifferential.ratio, 0.5f, axle * car.frontDifferential.ratio * 0.5f);
    else
        turning = axle * car.axleRatio;
    car.gearboxOut = turning * 0.5f;
    IF (car.declutched != 0)
        return;
    car.engine.speed = car.gearboxOut * car.currentRatio();
}
PHYSICS_MODEL(826669B0, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } });
}
} // namespace engine_from_wheels

// ---- ABS and traction control -----------------------------------------------------------------------------------
namespace assists
{
PHYSICS_BRANCHES
static void Abs(Car car)
{
    const Settings settings(car.base);
    float front, rear, reapply;
    IF (car.isAI != 0)
    {
        front = rear = car.absSlipAI;
        reapply = settings.ABSDurationAI;
    }
    else
    {
        // the limits open as the driver steers
        const float turned = std::fabs(float(car.steering)) * 0.00787401572f; // / 127
        IF (car.absFitted != 0)
        {
            front = MulAdd(car.absSlipFrontTurned - car.absSlipFront, turned, car.absSlipFront);
            rear = MulAdd(car.absSlipRearTurned - car.absSlipRear, turned, car.absSlipRear);
            reapply = car.absReapply;
        }
        else
        {
            front = MulAdd(settings.NoABSSlipDefFrontFullSteer - settings.NoABSSlipDefFrontNoSteer, turned, settings.NoABSSlipDefFrontNoSteer);
            rear = MulAdd(settings.NoABSSlipDefRearFullSteer - settings.NoABSSlipDefRearNoSteer, turned, settings.NoABSSlipDefRearNoSteer);
            reapply = settings.NoABSDisableTime;
        }
    }
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float limit = i < 2 ? front : rear;
        IF (wheel.sinceRelease < reapply) // still letting go
        {
            wheel.brake = 0.0f;
            car.absActing = 1;
            continue;
        }
        IF (!(wheel.brake > 0.0f))
            continue;
        IF ((wheel.slipForwardMean > limit && wheel.spin <= 0.0f) || (wheel.slipForwardMean < -limit && wheel.spin >= 0.0f)) // locking
            wheel.brake = 0.0f;
        else
        {
            IF (wheel.touching)
                continue;
            // off the ground: no more brake than slows the wheel at 1 g
            const float strength = wheel.brakeStrength * wheel.radius * wheel.radius * (car.mass * (kGravity * 0.25f));
            const float most = (wheel.tyre.inertia + wheel.inertia) * kGravity / Select(9.99999975e-05f - strength, 9.99999975e-05f, strength);
            wheel.brake = Clamp(AtMost(most, wheel.brake), 0.0f, 1.0f);
        }
        wheel.sinceRelease = 0.0f;
        car.absActing = 1;
    }
}

static void TractionControl(Car car)
{
    const Settings settings(car.base);
    const uint32_t wheels = car.driven == 2 ? 4 : 2;
    const float share = 1.0f / float(wheels);
    const float direction = car.gear != 0 ? 1.0f : -1.0f;

    // the car's speed, a backwards part of its velocity left out
    const Vector velocity = car.velocity, forward = car.forward;
    const float backwards = -(Dot(velocity, forward) * direction);
    const float undo = Select(-backwards, 0.0f, backwards) * direction;
    const Vector going = MulAdd(forward, undo, velocity);

    float limit = 1.0f;
    IF (car.isAI == 0)
        limit = car.tractionSlip;
    IF (Dot(going, going) > settings.TractionControlSpeed * settings.TractionControlSpeed * kMphSquared)
        limit = car.tractionSlipFast;

    float angle = 0.0f, slide = 0.0f, slip = 0.0f;
    for (uint32_t i = 0; i < wheels; i++)
    {
        const Wheel wheel = car.driveWheel(i);
        angle = wheel.slipSideMean + angle;
        slide = wheel.slideForward + slide;
        const float driving = wheel.slipForwardMean * direction;
        slip = Select(-driving, 0.0f, driving) + slip;
    }
    slip = slip * share;
    angle = std::fabs(angle * share);

    // full power up to the limit, none past limit + width; the limit comes down as the driven wheels slide sideways
    const float sideways = Ramp(angle, 0.0f, 1.0f, 1.0f, settings.tractionSideways(car.driven, car.isAI != 0));
    const float a = sideways * limit, b = a + settings.TCSFullEffectFricDiff;
    const float none = Lower(a, b), all = Higher(a, b);
    car.throttleCut = Select(none - slip, 0.0f, Select(slip - all, 1.0f, (slip - none) / (all - none)));

    IF (car.clutchMode == 1 && slip > car.tractionSlip)
    {
        // and hold the wheels themselves back to the limit
        const float cut = (1.0f - Clamp(car.tractionSlip / slip, 0.0f, 1.0f)) * (slide * share);
        for (uint32_t i = 0; i < wheels; i++)
        {
            const Wheel wheel = car.driveWheel(i);
            wheel.spin = wheel.spin + wheel.perRadius * cut;
        }
        engine_from_wheels::Update(car);
    }
}

void Update(Car car, float dt)
{
    const float pedal = float(car.brakePedal) * 0.00392156886f; // / 255
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        wheel.brake = pedal;
        wheel.sinceRelease = wheel.sinceRelease + dt;
    }
    stability::Control(car);

    const Settings settings(car.base);
    car.absActing = 0;
    IF (car.absFitted != 0 || float(car.brakePedal) * 0.00392156886f < settings.NoABSBrakeTravel)
        Abs(car);
    car.throttleCut = 0.0f;
    IF (car.noWheelspin == 0 && car.tractionFitted != 0)
        TractionControl(car);
}
PHYSICS_MODEL(8266A198, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace assists
} // namespace physics

PHYSICS_REPLACE(82664B28, physics::stability_brakes)
PHYSICS_REPLACE(82668628, physics::stability)
PHYSICS_REPLACE(826669B0, physics::engine_from_wheels)
PHYSICS_REPLACE(8266A198, physics::assists)
