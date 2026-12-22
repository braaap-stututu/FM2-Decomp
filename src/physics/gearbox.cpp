// Once a frame, before the substeps (the game's 82669FB0): what the driver asks for, fuel, the gears and the clutch, and
// the tyres' grip and heat.
#include "physics/forces.h"
#include "physics/random.h"
#include "physics/rotation.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_82666FE0); // tells the world of a gear change

namespace physics
{
// ---- the gears and the clutch -----------------------------------------------------------------------------------
namespace gearbox
{
PHYSICS_BRANCHES
// The lowest gear with the car's speed under 0.9 of what it reaches at the engine speed it changes up at
uint32_t GearFor(Car car)
{
    if (car.gear == 0)
        return 0;
    const float ahead = Dot(car.velocity, car.forward);
    for (uint32_t g = 1; g < car.gears; g++)
        if (ahead < car.gearSpeedUp(g) * car.driveWheel(0).radius / (car.axleRatio * car.gearRatio(g)) * 0.9f)
            return g;
    return car.gears - 1;
}

static void Tell(Car car, uint32_t wanted, uint32_t gear, uint32_t mode)
{
    t_context->r4.u64 = wanted;
    t_context->r5.u64 = gear;
    t_context->r6.u64 = mode;
    CallGame(sub_82666FE0, car.base, car.at);
}
static void MatchSpeeds(Car car)
{
    car.shiftTime = 0.0f;
    car.clutchTime = 0.0f;
    car.revving = 1;
    car.blip = 0.0f;
    car.clutchMode = ClutchMode::MatchingSpeed;
}

static void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 224);
    const Engine engine = car.engine;
    const float speedSquared = Dot(car.velocity, car.velocity), turningSquared = Dot(car.angularVelocity, car.angularVelocity);
    IF (car.clutchMode == ClutchMode::OnGrid)
    {
        // on the grid: first gear, clutch down, hand brake on
        car.handbrakeScale = 1.0f;
        car.gearWanted = 1;
        car.gear = 1;
        car.buttons = car.buttons | Buttons::HandBrake;
        car.declutched = 1;
        car.clutchPedal = 1.0f;
        return;
    }
    IF ((car.buttons & Buttons::GearUp) != 0)
    {
        IF (uint32_t(car.gearWanted) < car.gears - 1)
        {
            car.clutchMode = ClutchMode::Opening;
            car.gearWanted = car.gearWanted + 1;
            Tell(car, car.gearWanted, car.gear, ClutchMode::Opening);
        }
        car.buttons = car.buttons & ~Buttons::GearUp;
    }
    IF ((car.buttons & Buttons::GearDown) != 0)
    {
        IF (car.gearWanted != 0)
        {
            car.clutchMode = ClutchMode::Opening;
            car.gearWanted = car.gearWanted - 1;
            IF (speedSquared < 9.0f && car.gearWanted > 1)
                car.gearWanted = 1; // almost stopped: straight to first
            Tell(car, car.gearWanted, car.gear, ClutchMode::Opening);
            car.revving = 1;
        }
        car.buttons = car.buttons & ~Buttons::GearDown;
    }

    const float idle = car.idleSpeed;
    IF (!(engine.speed > idle))
    {
        // it never stalls
        car.clutchPedal = 1.0f;
        car.clutchMode = ClutchMode::Idling;
        engine.speed = idle;
        car.declutched = 1;
    }
    const uint8_t buttons = car.buttons;
    const bool handbrake = (buttons & Buttons::HandBrake) != 0;
    IF (handbrake && (!(engine.speed > idle) || car.clutchMode == ClutchMode::Idling || car.clutchMode == ClutchMode::Launching))
    {
        car.clutchPedal = 1.0f;
        car.declutched = 1;
        car.clutchMode = ClutchMode::HandBrake;
    }

    // stopped with no pedal pressed, the car brakes by itself
    IF (car.light != 0 || speedSquared >= 1.0f || turningSquared >= 0.25f || car.askedThrottle != 0 || (car.askedButtons & Buttons::Reverse) != 0
        || car.throttle != 0 || (buttons & Buttons::Reverse) != 0 || handbrake)
        car.stillTime = 0.0f;
    else
    {
        car.stillTime = car.stillTime + dt;
        IF (car.stillTime > 1.0f
            || (speedSquared < 0.09f && turningSquared < 0.040000003f && car.wheel(0).spin < 1.0f && car.wheel(1).spin < 1.0f
                && car.wheel(2).spin < 1.0f && car.wheel(3).spin < 1.0f))
            car.brakePedal = 255;
    }

    const bool automatic = car.automatic == 1;
    switch (uint32_t(car.clutchMode))
    {
    case ClutchMode::Idling:
    {
        IF (automatic)
        {
            car.gear = car.gearWanted;
            car.gearWanted = GearFor(car);
        }
        const uint32_t gear = car.gearWanted;
        car.gear = gear;
        const uint32_t wheels = car.drivenWheels();
        float spin = 0.0f;
        for (uint32_t i = 0; i < wheels; i++)
            spin = car.driveWheel(i).spin + spin;
        const float wheelSpeed = spin * (1.0f / float(wheels));
        IF (car.gearRatio(automatic && gear > 1 ? 1 : gear) * car.axleRatio * wheelSpeed > idle)
        {
            MatchSpeeds(car); // rolling fast enough to drive in gear
            break;
        }
        const float high = car.launchSpeedHigh, low = MulAdd(high - car.launchSpeedLow, 0.2f, car.launchSpeedLow);
        const float throttle = Share(car.throttle);
        IF (throttle > 0.1f && engine.speed > MulAdd(high - low, throttle, low) && Share(car.brakePedal) < 0.1f)
        {
            car.clutchTime = 0.0f;
            car.clutchMode = ClutchMode::Launching;
        }
        break;
    }
    case ClutchMode::Launching:
        IF (!(car.clutchPedal > 0.0f))
        {
            car.clutchPedal = 0.0f;
            car.clutchMode = ClutchMode::Driving;
        }
        else IF (Share(car.brakePedal) > 0.1f || handbrake)
        {
            car.clutchMode = ClutchMode::Idling;
            car.declutched = 1;
            car.clutchPedal = 1.0f;
        }
        break;
    case ClutchMode::Opening:
    {
        const float pedal = car.clutchPedal;
        car.declutched = 1;
        car.throttle = 0;
        IF (!(pedal < 1.0f))
        {
            car.shiftTime = 0.0f;
            car.clutchMode = ClutchMode::BetweenGears;
            car.clutchPedal = 1.0f;
        }
        break;
    }
    case ClutchMode::BetweenGears:
        car.throttle = 0;
        car.shiftTime = car.shiftTime + dt;
        IF (!(car.shiftTime < car.shiftLength * car.shiftScale))
        {
            car.shiftTime = 0.0f;
            car.blip = 0.0f;
            car.gear = car.gearWanted;
            car.clutchMode = ClutchMode::MatchingSpeed;
        }
        break;
    case ClutchMode::MatchingSpeed:
        car.shiftTime = car.shiftTime + dt;
        IF (!(car.shiftTime < 0.05f) && car.revving == 0)
        {
            car.clutchMode = ClutchMode::Closing;
            Tell(car, car.gear, car.gear, ClutchMode::Closing);
        }
        break;
    case ClutchMode::Closing:
        IF (!(car.clutchPedal > 0.0f))
        {
            car.clutchPedal = 0.0f;
            car.clutchMode = ClutchMode::Driving;
        }
        break;
    case ClutchMode::HandBrake:
        car.gear = car.gearWanted;
        IF (!handbrake)
        {
            IF (automatic)
            {
                const uint32_t best = GearFor(car);
                car.gearWanted = best;
                car.gear = best;
            }
            IF (uint32_t(car.gear) > 1)
                MatchSpeeds(car);
            else
                car.clutchMode = ClutchMode::Launching;
            car.clutchTime = 0.0f;
        }
        break;
    case ClutchMode::Held:
        car.declutched = 1;
        car.clutchPedal = 1.0f;
        break;
    default: // 2: driving
        break;
    }
}
PHYSICS_MODEL(82667050, None, 0x0)
{
    Update(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace gearbox

// ---- what the driver asks for -----------------------------------------------------------------------------------
namespace driver
{
PHYSICS_BRANCHES
static float Approach(float from, float to, float step) // (82574330)
{
    if (to - from > step)
        return from + step;
    if (to - from < -step)
        return from - step;
    return to;
}
static uint8_t Byte(float v) { return uint8_t(int64_t(Clamp(v, 0.0f, 255.0f) + 0.5f)); }

// The automatic gearbox's choices: gears up and down, and forwards or back by holding the brake at a standstill
static void Choose(Car car, float dt)
{
    const Settings settings(car.base);
    const float ahead = Dot(car.velocity, car.forward);
    car.buttons = car.buttons & ~Buttons::Gears; // (the driver's own gear changes don't count)
    const float throttle = Share(car.throttle);
    const uint8_t braking = car.brakePedal;
    const bool reverse = (car.buttons & Buttons::Reverse) != 0;
    const bool turning = std::fabs(ahead) < 1.0f && Share(braking) > 0.5f && throttle == 0.0f;
    IF (car.gear == 0)
    {
        IF (throttle > 0.0f && !reverse)
        {
            car.clutchPedal = 1.0f;
            car.gearWanted = 1;
            car.clutchMode = ClutchMode::Idling;
            car.declutched = 1;
            car.reverseTime = 0.0f;
        }
        else IF (reverse)
        {
            IF (car.isAI == 0)
                car.throttle = 255;
            car.reversing = 0;
            car.reverseTime = 0.0f;
        }
        else IF (car.reversing != 0)
        {
            IF (!turning)
            {
                car.reverseTime = 0.0f;
                return;
            }
            car.reverseTime = car.reverseTime + dt;
            IF (car.reverseTime > settings.ShiftReversePause)
            {
                car.reversing = 0;
                car.reverseTime = 0.0f;
            }
        }
        else
        {
            car.throttle = braking; // in reverse the brake pedal drives
            car.brakePedal = 0;
            IF (braking == 0 && std::fabs(ahead) > 1.0f)
                car.reversing = 1;
            car.reverseTime = 0.0f;
        }
        return;
    }

    IF (car.clutchMode == ClutchMode::Idling)
    {
        car.gearWanted = 1;
        car.gear = 1;
    }
    IF (reverse || turning)
    {
        car.reverseTime = car.reverseTime + dt;
        IF (reverse || car.reverseTime > settings.ShiftReversePause)
        {
            car.clutchPedal = 1.0f;
            car.declutched = 1;
            car.gearWanted = 0;
            car.clutchMode = ClutchMode::Idling;
            car.reversing = 0;
            car.reverseTime = 0.0f;
        }
    }
    else
        car.reverseTime = 0.0f;

    IF (car.clutchMode != ClutchMode::Driving || car.declutched != 0 || car.shifting != 0)
        return;
    const uint32_t gear = car.gear;
    const float speed = car.engine.speed;
    IF (speed < car.gearSpeedDown(gear))
    {
        IF (gear > 1)
            car.buttons = car.buttons | Buttons::GearDown;
    }
    else IF (speed > car.gearSpeedUp(gear) && gear < car.gears - 1)
    {
        // not while the wheels spin
        const uint32_t wheels = car.drivenWheels();
        bool spinning = false;
        for (uint32_t i = 0; i < wheels; i++)
            spinning = spinning || car.driveWheel(i).slipForwardMean > 1.1f;
        IF (!spinning)
            car.buttons = car.buttons | Buttons::GearUp;
    }
}
static void Ask(Car car, float dt)
{
    const Settings settings(car.base);
    const uint8_t waiting = car.buttons & Buttons::Gears; // gear changes asked for and not yet begun stay asked for
    car.pedals = car.askedPedals;
    car.buttons = (car.buttons & ~Buttons::Gears) | waiting;
    car.steerWord = car.askedSteer;
    IF (car.automatic == 1 && car.clutchMode != ClutchMode::OnGrid)
        Choose(car, dt);
    IF (car.isAI == 0)
    {
        car.throttleSmooth = Approach(car.throttleSmooth, float(car.throttle), settings.AccelDelaySpeed * dt * 255.0f);
        car.throttle = Byte(car.throttleSmooth);
        car.brakeSmooth = Approach(car.brakeSmooth, float(car.brakePedal), settings.BrakeDelaySpeed * dt * 255.0f);
        car.brakePedal = Byte(car.brakeSmooth);
        car.handbrakeScale = Approach(car.handbrakeScale, float(car.buttons >> 7), settings.HandBrakeDelaySpeed * dt);
    }
    car.throttlePedal = Share(car.throttle);
}
PHYSICS_MODEL(826602A0, None, 0x0)
{
    Ask(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace driver

// ---- fuel -------------------------------------------------------------------------------------------------------
namespace fuel
{
PHYSICS_BRANCHES
// Fuel goes by the fastest wheel's speed (at least 10 m/s) and the throttle. Out of it, the engine sputters: with
// simulation 2 it dies after 30 s
static void Burn(Car car, float dt)
{
    const Settings settings(car.base);
    const Engine engine = car.engine;
    const uint32_t kind = car.tyreSimulation;
    const float counts = kind == Realism::Off ? 0.0f : 1.0f;
    float fastest = 1e1f;
    for (uint32_t i = 0; i < 4; i++)
        fastest = AtLeast(fastest, std::fabs(car.wheel(i).radius * car.wheel(i).spin));
    const float rolling = fastest * 0.025f * settings.FuelConsumptionScale;
    const float burnt = MulAdd(car.fuelFull - car.fuelIdle, Share(car.throttle), car.fuelIdle) * rolling * counts;
    const float least = car.isAI != 0 ? 0.001f : 0.0f; // (the AI never runs out)
    const float after = SubMul(engine.fuel, burnt, dt);
    const float left = Select(least - after, least, after); // (AtLeast would leave an empty tank at -0)
    engine.fuel = left;
    IF (left != 0.0f)
    {
        engine.emptyTime = 0.0f;
        engine.emptyNext = 0.0f;
        engine.sputtering = 0;
        return;
    }
    IF (!(engine.emptyTime < 3e1f) && kind == Realism::Full)
    {
        car.throttle = 0;
        engine.sputtering = 0;
        return;
    }
    engine.emptyTime = engine.emptyTime + dt;
    IF (!(engine.emptyTime < engine.emptyNext))
    {
        const bool starts = engine.sputtering == 0;
        engine.sputtering = starts;
        engine.emptyNext = RandomBetween(car, 0.1f, starts ? 1.5f : 0.8f) + engine.emptyTime;
    }
}
PHYSICS_MODEL(8265D5D8, None, 0x0)
{
    Burn(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace fuel

// ---- the tyres' grip --------------------------------------------------------------------------------------------
namespace grips
{
PHYSICS_BRANCHES
static void Update(Car car, float dt)
{
    const Settings settings(car.base);
    const TyreData tyre = car.wheel(0).tyre;
    const float slow = tyre.driveSpeedSlow, fast = tyre.driveSpeedFast;
    car.driveGrip = Ramp(Dot(car.velocity, car.velocity), slow * slow, tyre.driveGripSlow, fast * fast, tyre.driveGripFast);
    // grip by the distance from the racing line; the game passes 0 for it, so every car has the grip on the line
    const float onRoad = Ramp(0.0f, settings.RacingLineFricDist0, settings.RacingLineFricScale0, settings.RacingLineFricDist1, settings.RacingLineFricScale1);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        float scale = 1.0f;
        IF (wheel.touching && !(car.surfaces[wheel.contactData.surface].grip < 0.95f))
            scale = onRoad;
        wheel.gripAllScale = scale;
        tyre_heat::Update(car, wheel, dt);
    }
}
PHYSICS_MODEL(826684A0, None, 0x0)
{
    Update(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace grips

// ---- all of them ------------------------------------------------------------------------------------------------
namespace before_frame
{
PHYSICS_BRANCHES
void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 112);
    car.positionLast = car.position;
    const auto drives = [&] { return car.light == 0 || car.isAI != 0; };
    IF (drives())
        driver::Ask(car, dt);
    fuel::Burn(car, dt);
    IF (drives())
        gearbox::Update(car, dt);
    grips::Update(car, dt);
    IF (car.measuring != 0)
    {
        const Wheel wheel = car.driveWheel(3);
        const uint32_t rolled = car.at + 0xF20, time = car.at + 0xF28;
        const double step = std::fabs(double(wheel.radius) * double(wheel.spin) * double(dt));
        lift::Store<double>(car.base, time, double(dt) + lift::Load<double>(car.base, time));
        lift::Store<double>(car.base, rolled, step + lift::Load<double>(car.base, rolled));
    }
}
PHYSICS_MODEL(82669FB0, None, 0x0)
{
    Update(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace before_frame

// ---- after the substeps: the acceleration cameras and gauges show -----------------------------------------------
namespace shown
{
PHYSICS_BRANCHES
void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 176);
    const float time = Select(1e-7f - dt, 1e-7f, dt), perTime = 1.0f / time;
    const Out velocity{ { car.base, frame.at + 96 } }, smooth{ { car.base, car.at + 0xE90 } };
    velocity.all = (car.position - car.positionLast) * perTime;
    IF (Dot(velocity.all, velocity.all) > 31975.16f) // 400 mph: it was put somewhere else
    {
        velocity.none();
        smooth.none();
    }
    else
    {
        const Vector now = (velocity.all - car.velocityShown) * perTime;
        smooth.all = MulAdd(now - smooth.all, AtMost(time * 15.0f, 1.0f), smooth.all);
    }
    smooth.all = LimitLength(smooth.all, 196.133f); // at most 20 g
    car.positionLast = car.position;
    car.velocityShown = velocity.all;
}
PHYSICS_MODEL(8265D7B8, None, 0x0)
{
    Update(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace shown
} // namespace physics

PHYSICS_REPLACE(82667050, physics::gearbox)
PHYSICS_REPLACE(826602A0, physics::driver)
PHYSICS_REPLACE(8265D5D8, physics::fuel)
PHYSICS_REPLACE(826684A0, physics::grips)
PHYSICS_REPLACE(82669FB0, physics::before_frame)
PHYSICS_REPLACE(8265D7B8, physics::shown)
