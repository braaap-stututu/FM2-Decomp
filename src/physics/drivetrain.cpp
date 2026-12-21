// From the engine to the wheels: the engine's torque (8265F948 on the map 8265F878), the clutch (82666A68), the brakes
// (826698B0), and the wheels' and engine's accelerations through a limited-slip differential (8266AA18).
// Torques are in 100 Nm, inertias in 100 kg m^2.
#include "physics/car.h"

PPC_FUNC(sub_8265F558);
PPC_FUNC(sub_82667AF0);
PPC_FUNC(sub_82666B38);

namespace physics
{
namespace engine_map
{
PHYSICS_BRANCHES
// The torque at a speed and throttle: between the closed- and the open-throttle curve
static float Torque(Engine engine, float throttle, float speed)
{
    const float last = engine.mapLast;
    const float x = Clamp(speed, Select(-last, last, 0.0f), Select(-last, 0.0f, last));
    const uint32_t cell = std::min(uint32_t(int64_t(engine.mapPerStep * x)), engine.mapCount - 2);
    const float part = SubMul(x, engine.mapStep, float(cell)) * engine.mapPerStep;
    const float closed = MulAdd(engine.mapClosed[cell + 1] - engine.mapClosed[cell], part, engine.mapClosed[cell]);
    const float open = MulAdd(engine.mapOpen[cell + 1] - engine.mapOpen[cell], part, engine.mapOpen[cell]);
    return MulAdd(open - closed, throttle, closed);
}
PHYSICS_MODEL(8265F878, Float, 0x0)
{
    ctx.f1.f64 = Torque(Engine{ { base, ctx.r3.u32 } }, float(ctx.f1.f64), float(ctx.f2.f64));
}
} // namespace engine_map

namespace engine_torque
{
PHYSICS_BRANCHES
// A boost's factor, more or less of it at this engine speed
static float AtSpeed(float factor, float speed, float low, float lowShare, float high, float highShare)
{
    return Ramp(speed, low, MulAdd(lowShare, factor - 1.0f, 1.0f), high, MulAdd(highShare, factor - 1.0f, 1.0f));
}

static float Torque(Car car)
{
    const Engine engine = car.engine;
    const float speed = engine.speed;
    const float throttle = CallGame(sub_8265F558, car.base, car.at + 0x4E0); // (what the driver and the limiter leave)
    float torque = engine_map::Torque(engine, throttle, speed);
    IF (torque > 0.0f)
    {
        float extra = 1.0f, turbo = 1.0f, charger = 1.0f;
        IF (engine.extraOn != 0)
            extra = MulAdd(AtMost(engine.extraLeft / car.extraFull, 1.0f), car.extraFactor - 1.0f, 1.0f);
        IF (car.turbo != 0)
        {
            turbo = Ramp(engine.turboBoost, car.turboLow, car.turboFactorLow, car.turboHigh, car.turboFactorHigh);
            IF (turbo > 1.0f)
                turbo = AtSpeed(turbo, engine.speed, car.turboSpeedLow, car.turboShareLow, car.turboSpeedHigh, car.turboShareHigh);
        }
        IF (car.charger != 0)
        {
            charger = Ramp(engine.chargerBoost, car.chargerLow, AtMost(car.chargerFactorLow, 1.0f), car.chargerHigh, car.chargerFactorHigh);
            IF (charger > 1.0f)
                charger = AtSpeed(charger, engine.speed, car.chargerSpeedLow, car.chargerShareLow, car.chargerSpeedHigh, car.chargerShareHigh);
        }
        torque = ((((charger - 1.0f) + (turbo - 1.0f)) + (extra - 1.0f)) + 1.0f) * torque;
        IF (engine.cut != 0)
            torque = torque * 0.0500000007f;
        torque = engine.torqueScale * torque;
    }
    float health = engine.health;
    IF (car.assistPreset != 0)
        health = Select(0.330000013f - health, 0.330000013f, health);
    return health * torque;
}
PHYSICS_MODEL(8265F948, Float, 0x0)
{
    ctx.f1.f64 = Torque(Car{ { base, ctx.r3.u32 } });
}
} // namespace engine_torque

namespace clutch
{
PHYSICS_BRANCHES
// The torque a slipping clutch passes: all it can hold, one way or the other, less the pedal
static float Torque(Car car, float engineTorque)
{
    const float slipping = SubMul(car.engine.speed, car.gearboxOut, car.currentRatio());
    const float full = lift::Load<float>(car.base, 0x829B6700); // 31.4 rad/s, 300 rpm
    const float holds = AtLeast(std::fabs(engineTorque) + 4.0f, car.clutchLeast);
    const float lo = Select(-full - full, full, -full), hi = Select(-full - full, -full, full);
    const float inside = MulSub((slipping - lo) / (hi - lo), 2.0f, 1.0f);
    const float way = Select(lo - slipping, -1.0f, Select(slipping - hi, 1.0f, inside));
    return way * (holds * (1.0f - car.clutchPedal));
}
PHYSICS_MODEL(82666A68, Float, 0x0)
{
    ctx.f1.f64 = Torque(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace clutch

namespace brakes
{
PHYSICS_BRANCHES
// How hard the driver brakes for a pedal position: a line through four points
static float Response(Settings settings, float pedal)
{
    int i = 2;
    IF (pedal <= settings.brakePedal(1))
        i = 0;
    else IF (pedal <= settings.brakePedal(2))
        i = 1;
    return Ramp(pedal, settings.brakePedal(i), settings.brakeResponse(i), settings.brakePedal(i + 1), settings.brakeResponse(i + 1));
}

// The brake torque on a wheel, against its spin (easing off below pi rad/s)
static float Torque(Car car, Wheel wheel)
{
    IF (car.assistPreset == 0)
    {
        wheel.braking = Response(Settings(car.base), wheel.brake) * wheel.brakeStrength * wheel.brakeHealth;
        const float atSpeed = CallGame(sub_82667AF0, car.base, car.at + 0xE80, Dot(car.velocity, car.forward));
        wheel.braking = atSpeed * wheel.braking;
    }
    else
        wheel.braking = wheel.brakeStrength * wheel.brakeHealth * wheel.brake;
    IF ((car.buttons & 0x80) != 0)
    {
        float scale = 1.0f;
        IF (car.assistPreset == 0)
            scale = car.handbrakeScale;
        wheel.braking = MulAdd(wheel.handbrakeStrength, scale, wheel.braking);
    }
    constexpr float kPi = 3.1415927410125732f;
    const float spin = wheel.spin;
    const float inside = MulAdd((spin + kPi) / (kPi + kPi), -2.0f, 1.0f);
    const float against = Select(-kPi - spin, 1.0f, Select(spin - kPi, -1.0f, inside));
    return against * (car.mass * (kGravity * 0.25f) * wheel.radius * wheel.braking);
}
PHYSICS_MODEL(826698B0, Float, 0x0)
{
    ctx.f1.f64 = Torque(Car{ { base, ctx.r3.u32 } }, Wheel{ { base, ctx.r4.u32 } });
}
} // namespace brakes

namespace wheel_inertia
{
PHYSICS_BRANCHES
// The game makes slow wheels twice as heavy to turn, to keep them steady: by how much, from the slide and the speed
static float Steadying(Wheel wheel)
{
    const float bySlide = Ramp(std::fabs(wheel.slideForward), 10.0f, 2.0f, 15.0f, 1.0f);
    return Ramp(std::fabs(wheel.groundSpeed), 20.0f, bySlide, 25.0f, 1.0f);
}
PHYSICS_MODEL(826617E0, Float, 0x200)
{
    ctx.f1.f64 = Steadying(Wheel{ { base, ctx.r3.u32 } });
}
} // namespace wheel_inertia

namespace drivetrain
{
PHYSICS_BRANCHES
static void Accelerate(Car car, Rates rates)
{
    const Wheel a = car.driveWheel(0), b = car.driveWheel(1), c = car.driveWheel(2), d = car.driveWheel(3);
    const Engine engine = car.engine;
    const Differential differential = car.differential;
    const float ratio = car.currentRatio(), final = differential.ratio;
    const float shaft = car.shaftInertia * car.inertiaScale, gears = car.gearInertia * car.inertiaScale;

    // the wheels turn twice as hard at a standstill as from 20 m/s up (on top of Steadying)
    const float scale = Ramp(Dot(car.velocity, car.velocity), 0.0f, 2.0f, 400.0f, 1.0f) * car.inertiaScale;
    const auto inertia = [&](Wheel w) { return wheel_inertia::Steadying(w) * (w.tyre.inertia + w.inertia) * scale; };
    const float ia = inertia(a), ib = inertia(b), ic = inertia(c), id = inertia(d);

    const float throttleCut = car.throttleCut;
    float torque = engine_torque::Torque(car);
    torque = MulAdd(-torque, throttleCut, torque);

    // what reaches the differential, and the inertia the wheels feel through it
    float passed = 0.0f, reflected;
    IF (car.declutched == 0)
    {
        passed = torque;
        reflected = MulAdd(ratio * ratio, engine.inertia, gears) + shaft;
    }
    else
    {
        passed = clutch::Torque(car, torque);
        reflected = gears + shaft;
    }
    const float load = ratio * passed * car.gearEfficiency * final;
    reflected = reflected * final * final;

    // the differential holds the faster wheel back, more under load
    const float most = Ramp(load, 0.0f, differential.lockIdle, differential.fullLoad, differential.lockLoaded);
    const float lock = Ramp(a.spin - b.spin, -differential.fullLockSpeed, -most, differential.fullLockSpeed, most);

    const auto resisting = [&](Wheel w)
    {
        const float brake = brakes::Torque(car, w);
        return SubMul(brake, w.radius, w.forceForward);
    };
    const float half = load * 0.5f;
    const float ta = (resisting(a) + half) - lock;
    const float tb = (resisting(b) + lock) + half;
    // both wheels turn the shaft, so each one's torque speeds the other up:
    // (ia + r/4) a' + r/4 b' = ta and the same for b, solved
    const float whole = MulAdd(ib + ia, reflected, ib * ia * 4.0f);
    const float across = ta * reflected - tb * reflected, back = tb * reflected - ta * reflected;
    const float da = MulAdd(ta * ib, 4.0f, across) / whole;
    const float db = MulAdd(tb * ia, 4.0f, back) / whole;
    const float dc = resisting(c) / ic;
    const float dd = resisting(d) / id;
    float de;
    IF (car.declutched == 0)
        de = (db + da) * final * 0.5f * ratio;
    else
        de = (torque - passed) / engine.inertia;

    rates.setWheelSpin(car.wheelIndex(a), da);
    rates.setWheelSpin(car.wheelIndex(b), db);
    rates.setWheelSpin(car.wheelIndex(c), dc);
    rates.setWheelSpin(car.wheelIndex(d), dd);
    rates.engine = de;
    rates.clutch = CallGame(sub_82666B38, car.base, car.at);

    // for the gauges
    const auto share = [](float v) { return Clamp(v, -1.0f, 1.0f); };
    engine.torque = torque;
    float ofTorque;
    IF (torque < 0.0f)
        ofTorque = -(car.perMostDrag * torque);
    else
        ofTorque = car.perMostTorque * torque;
    const float power = engine.speed * torque;
    engine.power = power;
    engine.torqueShare = share(ofTorque);
    float ofPower;
    IF (power < 0.0f)
        ofPower = -(car.perMostDragPower * power);
    else
        ofPower = car.perMostPower * power;
    engine.torqueLeft = SubMul(torque, de, engine.inertia);
    engine.powerShare = share(ofPower);
}
PHYSICS_MODEL(8266AA18, None, 0x0)
{
    Accelerate(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } });
}
} // namespace drivetrain
} // namespace physics

PHYSICS_REPLACE(8265F878, physics::engine_map)
PHYSICS_REPLACE(8265F948, physics::engine_torque)
PHYSICS_REPLACE(82666A68, physics::clutch)
PHYSICS_REPLACE(826698B0, physics::brakes)
PHYSICS_REPLACE(826617E0, physics::wheel_inertia)
PHYSICS_REPLACE(8266AA18, physics::drivetrain)
