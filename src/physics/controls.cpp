// Before each substep (the game's 8266B770): the engine's throttle through gear changes, limiter and misfires, nitrous,
// the assists, and the help against rolling over. Also the boosts, which the game updates after the substep.
#include "physics/forces.h"
#include "physics/random.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_826600B0); // the throttle a gear change starts from (?)
PPC_FUNC(sub_82675580); // a new event
PPC_FUNC(sub_82674DE0); // tells the world of it
PPC_FUNC(sub_82572F48); // vector times matrix

namespace physics
{
// ---- the throttle in a gear change ------------------------------------------------------------------------------
namespace change_throttle
{
PHYSICS_BRANCHES
static void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 144);
    IF (car.clutchMode != 5 && car.clutchMode != 6)
        return;
    const Engine engine = car.engine;
    IF (car.revving != 0)
    {
        // changing down: full throttle until the engine is at the speed the lower gear will ask of it
        const float ahead = Dot(car.velocity, car.forward);
        car.blip = 1.0f;
        car.throttle = 255;
        const float asked = car.gearRatio(car.gearWanted) * car.axleRatio * ahead / car.driveWheel(0).radius;
        IF (!(engine.speed < AtMost(asked, engine.redline)))
        {
            car.revving = 0;
            car.blip = CallGame(sub_826600B0, car.base, car.at + 0x4E0);
            car.clutchMode = 6;
        }
        return;
    }
    // as the clutch comes in, a throttle that brings the engine to the speed the wheels turn it at, and from there
    // back to the driver's
    const float idle = car.idleSpeed, redline = engine.redline;
    const float gears = Ramp(car.gearboxOut * car.currentRatio(), idle, 0.0f, redline, 1.0f);
    const float now = Ramp(engine.speed, idle, 0.0f, redline, 1.0f);
    const float pedal = car.throttlePedal;
    const float wanted = Clamp(MulAdd(pedal, 0.200000003f, AtMost(gears, 0.949999988f)), 0.0f, 1.0f);
    car.blip = MulAdd((wanted - now) * 3.0f, dt, car.blip);
    const float blip = Clamp(car.blip, 0.0f, 1.0f);
    car.blip = blip;
    car.throttle = uint8_t(int64_t(MulAdd(blip - pedal, car.clutchPedal, pedal) * 255.0f));
}
PHYSICS_MODEL(82664670, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace change_throttle

// ---- the limiter and misfires -----------------------------------------------------------------------------------
namespace limiter
{
PHYSICS_BRANCHES
// No throttle for 0.04 s each time the engine passes the limit. Far past it (150 rpm) it wears
static void Update(Car car, float dt)
{
    const Engine engine = car.engine;
    IF (engine.speed > car.limiterSpeed)
    {
        engine.cutTime = 0.0f;
        engine.limiting = 1;
        IF (car.light == 0 && engine.speed > car.limiterSpeed + 15.7079544f && car.assistPreset == 0 && car.damageKind == 2)
        {
            engine.wear = AtMost(MulAdd(Settings(car.base).value(0xD0), dt, engine.wear), 1.0f);
            engine.health = MulAdd(Clamp(engine.wear, 0.0f, 1.0f), car.healthWorn - car.healthNew, car.healthNew);
        }
    }
    IF (engine.limiting == 0)
        return;
    IF (engine.cutTime > 0.0399999991f)
        engine.limiting = 0;
    else
    {
        engine.cutTime = engine.cutTime + dt;
        car.throttle = 0;
    }
}
PHYSICS_MODEL(826648C8, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace limiter

namespace misfires
{
PHYSICS_BRANCHES
// A worn engine drops out for 0.08 s now and then, more often the more it is worn
static void Update(Car car, float dt)
{
    const Settings settings(car.base);
    const Engine engine = car.engine;
    float most = settings.value(0xD8);
    IF (car.damageKind != 2)
        most = most * 0.5f;
    const float wear = Clamp(engine.wear, 0.0f, 1.0f);
    const float random = Random01(car);
    IF (random < Ramp(wear, settings.value(0xD4), 0.0f, 1.0f, most) * dt)
    {
        engine.missTime = 0.0f;
        engine.missing = 1;
    }
    IF (engine.missing != 0)
    {
        IF (engine.missTime > 0.0799999982f)
            engine.missing = 0;
        else
        {
            engine.missTime = engine.missTime + dt;
            car.throttle = 0;
        }
    }
}
PHYSICS_MODEL(826649E0, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace misfires

// ---- the boosts -------------------------------------------------------------------------------------------------
namespace nitrous
{
PHYSICS_BRANCHES
static void Update(Car car, float dt)
{
    const Engine engine = car.engine;
    IF (engine.nitrous != 0 && !(float(car.throttle) * 0.00392156886f < 0.99000001f) && !(engine.speed < car.nitrousFrom)
        && !(engine.speed > car.nitrousTo) && !(engine.nitrousUsed > car.nitrousSupply))
    {
        engine.nitrousUsed = engine.nitrousUsed + dt;
        engine.nitrousOn = 1;
        engine.nitrousTime = dt + engine.nitrousTime;
    }
    else
    {
        engine.nitrousOn = 0;
        engine.nitrousTime = 0.0f;
    }
}
PHYSICS_MODEL(8265DBA8, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace nitrous

namespace supercharger
{
PHYSICS_BRANCHES
// Its boost follows the throttle and the engine's speed within a fifteenth of a second or so
void Update(Car car, float dt)
{
    IF (car.charger == 0)
        return;
    const Engine engine = car.engine;
    const float most = Ramp(engine.speed, 0.0f, car.chargerSlow, engine.redline, car.chargerHigh);
    const float wanted = MulAdd(most - car.chargerLow, float(car.throttle) * 0.00392156886f, car.chargerLow);
    const float boost = engine.chargerBoost;
    engine.chargerBoost = MulAdd((wanted - boost) * 15.0f, dt, boost);
}
PHYSICS_MODEL(8265D270, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace supercharger

namespace turbo
{
PHYSICS_BRANCHES
// The turbo stores what the engine's power gives it, with an inertia: that is the lag. Letting go of the throttle shuts it
void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 144);
    IF (car.turbo == 0)
        return;
    const Engine engine = car.engine;
    const float throttle = float(car.throttle) * 0.00392156886f;
    IF (engine.turboShut != 0)
    {
        IF (throttle > 0.0500000007f)
            engine.turboShut = 0;
    }
    else IF (throttle < 0.00999999978f && engine.limiting == 0 && engine.missing == 0)
    {
        engine.turboShut = 1;
        IF (car.surfaces.at != 0)
        {
            // the blow-off's sound, by a virtual that says whether this car makes any
            PPCContext& ctx = *t_context;
            uint8_t* const base = car.base;
            ctx.r3.u64 = car.at;
            PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, car.at) + 8));
            ctx.fpscr.disableFlushMode();
            IF (ctx.r3.u8 != 0)
            {
                CallGame(sub_82675580, base, frame.at + 80);
                const float loud = Ramp(engine.turboBoost, car.turboLow, 0.0f, car.turboHigh, 1.0f);
                lift::Store<uint32_t>(base, frame.at + 88, car.at);
                lift::Store<float>(base, frame.at + 92, loud);
                ctx.r4.u64 = frame.at + 80;
                CallGame(sub_82674DE0, base, car.surfaces.at);
            }
        }
    }

    const bool shut = engine.turboShut != 0;
    float power = 0.0f;
    IF (!shut) // from 10 to 1,000 hp
        power = Clamp(engine.power, float(74.569987346902735), float(7456.9987346902735));
    engine.turboSpinRate = (power - engine.turboSpin) / car.turboInertia;
    const float most = car.turboSpinHigh;
    engine.turboSpin = MulAdd(engine.turboSpinRate, dt, engine.turboSpin);
    const float spin = Clamp(engine.turboSpin, Lower(0.0f, most), Higher(0.0f, most));
    engine.turboSpin = spin;
    float wanted = 3.67499995f;
    IF (!shut)
        wanted = Ramp(spin, car.turboSpinLow, car.turboLow, most, car.turboHigh);
    const float boost = engine.turboBoost;
    engine.turboBoost = MulAdd((wanted - boost) * 15.0f, dt, boost);
}
PHYSICS_MODEL(82663170, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace turbo

// ---- the help against rolling over ------------------------------------------------------------------------------
namespace righting
{
PHYSICS_BRANCHES
// A car leaning further than a set angle is turned back upright, about the level axis it leans over: a spring towards
// that angle and a damper. Leaning further still, its rotation that way is stopped and some of it turned round
static void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 128);
    const Settings settings(car.base);
    const Out up{ { car.base, car.at + 0x30 } };
    const float upright = up.axis[1], from = settings.value(0x2A0);
    IF (settings.flag(0x29C) == 0 || !(upright < from))
        return;
    using lift::vmx::FromW;
    const Vector leaning{ FromW(0, std::bit_cast<uint32_t>(float(up.axis[2])), 0, std::bit_cast<uint32_t>(float(up.axis[0]))) };
    const Vector sky{ FromW(0, 0, std::bit_cast<uint32_t>(1.0f), 0) };
    const Vector axis = Cross(sky, Normalize(leaning)); // rolling over turns this way

    IF (upright < settings.value(0x2A4))
    {
        const float over = Dot(car.angularVelocity, axis);
        IF (over > 0.0f)
            car.angularVelocity = car.angularVelocity - axis * ((settings.value(0x2B4) + 1.0f) * over);
    }
    const float over = Dot(car.angularVelocity, axis);
    float damping = settings.value(0x2B0);
    IF (over > 0.0f)
        damping = settings.value(0x2AC);
    const float push = MulSub(settings.value(0x2A0) - upright, -settings.value(0x2A8), over * damping) * dt;
    car.angularVelocity = MulAdd(axis, push, car.angularVelocity);
    lift::VSet(t_context->v1.u8, car.angularVelocity.v);
    t_context->r4.u64 = car.at + Car::kWorldInertia;
    CallGame(sub_82572F48, car.base, car.at + 0x70); // the angular momentum
}
PHYSICS_MODEL(8265D900, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace righting

// ---- the ratio while changing gear ------------------------------------------------------------------------------
namespace shift_ratio
{
PHYSICS_BRANCHES
// In a change the gearbox has the ratio that keeps the engine at the launch speed, up to that of first (or reverse)
static void Update(Car car)
{
    IF (car.shifting == 0)
        return;
    IF (car.gear == 0)
    {
        const float reverse = car.gearRatio(0);
        car.shiftRatio = reverse;
        IF (car.clutchMode == 2 && car.gearboxOut < -9.99999975e-06f)
            car.shiftRatio = car.launchSpeedHeld / car.gearboxOut;
        car.shiftRatio = AtLeast(car.shiftRatio, reverse);
    }
    else
    {
        const float first = car.gearRatio(1);
        car.shiftRatio = first;
        car.gear = 1;
        IF (car.clutchMode == 2 && car.gearboxOut > 9.99999975e-06f)
            car.shiftRatio = car.launchSpeedHeld / car.gearboxOut;
        car.shiftRatio = AtMost(car.shiftRatio, first);
    }
}
PHYSICS_MODEL(8265DAF8, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } });
}
} // namespace shift_ratio

// ---- all of them ------------------------------------------------------------------------------------------------
namespace before_substep
{
PHYSICS_BRANCHES
void Update(Car car, float dt)
{
    const StackFrame outer(car.base, 112);
    {
        const StackFrame frame(car.base, 112); // (8266B678)
        change_throttle::Update(car, dt);
        limiter::Update(car, dt);
        misfires::Update(car, dt);
        nitrous::Update(car, dt);
        assists::Update(car, dt);
        // (8266A198 saves its caller's r30 here, and righting's Transform leaves it in an unused lane, car+0x7C)
        lift::Store<uint64_t>(car.base, frame.at - 24, t_context->r30.u64);
    }
    righting::Update(car, dt);
    shift_ratio::Update(car);
}
PHYSICS_MODEL(8266B770, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace before_substep
} // namespace physics

PHYSICS_REPLACE(82664670, physics::change_throttle)
PHYSICS_REPLACE(826648C8, physics::limiter)
PHYSICS_REPLACE(826649E0, physics::misfires)
PHYSICS_REPLACE(8265DBA8, physics::nitrous)
PHYSICS_REPLACE(8265D270, physics::supercharger)
PHYSICS_REPLACE(82663170, physics::turbo)
PHYSICS_REPLACE(8265D900, physics::righting)
PHYSICS_REPLACE(8265DAF8, physics::shift_ratio)
PHYSICS_REPLACE(8266B770, physics::before_substep)
