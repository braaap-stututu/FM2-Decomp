// From the engine to the wheels: the engine's torque (8265F948 on the map 8265F878), the clutch (82666A68), the brakes
// (826698B0), and the wheels' and engine's accelerations through a limited-slip differential (8266AA18).
// Torques are in 100 Nm, inertias in 100 kg m^2.
#include "physics/forces.h"

PPC_FUNC(sub_82572AF8); // solves a 4x4

namespace physics
{
namespace engine_map
{
PHYSICS_BRANCHES
// The torque at a speed and throttle: between the closed- and the open-throttle curve
static float Torque(Engine engine, float throttle, float speed)
{
    const float last = engine.mapLast;
    const float x = Clamp(speed, Lower(0.0f, last), Higher(0.0f, last));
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

namespace coasting_throttle
{
PHYSICS_BRANCHES
// The throttle at which the engine neither pulls nor brakes at this speed
float Find(Engine engine)
{
    const float speed = engine.speed;
    const float open = engine_map::Torque(engine, 1.0f, speed), closed = engine_map::Torque(engine, 0.0f, speed);
    const float lo = Lower(closed, open), hi = Higher(closed, open);
    return Select(lo, 0.0f, Select(-hi, 1.0f, -lo / (hi - lo)));
}
PHYSICS_MODEL(826600B0, Float, 0x0)
{
    ctx.f1.f64 = Find(Car{ { base, ctx.r3.u32 - 0x4E0 } }.engine);
}
} // namespace coasting_throttle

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
    const float throttle = float(car.throttle) * 0.00392156886f; // / 255
    float torque = engine_map::Torque(engine, throttle, speed);
    IF (torque > 0.0f)
    {
        float nitrous = 1.0f, turbo = 1.0f, charger = 1.0f;
        IF (engine.nitrousOn != 0)
            nitrous = MulAdd(AtMost(engine.nitrousTime / car.nitrousRamp, 1.0f), car.nitrousFactor - 1.0f, 1.0f);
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
        torque = ((((charger - 1.0f) + (turbo - 1.0f)) + (nitrous - 1.0f)) + 1.0f) * torque;
        IF (engine.sputtering != 0)
            torque = torque * 0.0500000007f;
        torque = engine.torqueScale * torque;
    }
    float health = engine.health;
    IF (car.isAI != 0)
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
    const float lo = Lower(-full, full), hi = Higher(-full, full);
    const float inside = MulSub((slipping - lo) / (hi - lo), 2.0f, 1.0f);
    const float way = Select(lo - slipping, -1.0f, Select(slipping - hi, 1.0f, inside));
    return way * (holds * (1.0f - car.clutchPedal));
}
PHYSICS_MODEL(82666A68, Float, 0x0)
{
    ctx.f1.f64 = Torque(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace clutch

namespace brake_speed
{
PHYSICS_BRANCHES
PHYSICS_MODEL(82667AF0, Float, 0x0)
{
    ctx.f1.f64 = Car{ { base, ctx.r3.u32 - 0xE80 } }.brakeBySpeed(float(ctx.f1.f64));
}
} // namespace brake_speed

namespace brakes
{
PHYSICS_BRANCHES
// How hard the driver brakes for a pedal position: a line through four points
static float Response(Settings settings, float pedal)
{
    int i = 2;
    IF (pedal <= settings.brakeInput(1))
        i = 0;
    else IF (pedal <= settings.brakeInput(2))
        i = 1;
    return Ramp(pedal, settings.brakeInput(i), settings.brakeOutput(i), settings.brakeInput(i + 1), settings.brakeOutput(i + 1));
}

// The brake torque on a wheel, against its spin (easing off below pi rad/s)
static float Torque(Car car, Wheel wheel)
{
    const StackFrame frame(car.base, 144);
    IF (car.isAI == 0)
    {
        wheel.braking = Response(Settings(car.base), wheel.brake) * wheel.brakeStrength * wheel.brakeHealth;
        const float atSpeed = car.brakeBySpeed(Dot(car.velocity, car.forward));
        wheel.braking = atSpeed * wheel.braking;
    }
    else
        wheel.braking = wheel.brakeStrength * wheel.brakeHealth * wheel.brake;
    IF ((car.buttons & 0x80) != 0)
    {
        float scale = 1.0f;
        IF (car.isAI == 0)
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

namespace clutch_pedal
{
PHYSICS_BRANCHES
// How fast the pedal moves (1/s, down is positive). Off the line it is what holds the engine at the speed to launch at:
// a mix by the throttle of a lower and a higher speed, both of which come down over the first 1.5 s
static float Rate(Car car)
{
    const StackFrame frame(car.base, 192);
    const int32_t mode = car.clutchMode;
    IF (mode == 1)
    {
        IF (!(car.clutchPedal > 0.0f))
            return 0.0f;
        const uint32_t wheels = car.driven == 2 ? 4 : 2;
        float spin = 0.0f, slip = 0.0f;
        for (uint32_t i = 0; i < wheels; i++)
        {
            spin = car.driveWheel(i).spin + spin;
            slip = std::fabs(car.driveWheel(i).slipForwardMean) + slip;
        }
        const float share = 1.0f / float(wheels);
        slip = slip * share;
        uint32_t gear = car.gear;
        IF (car.automatic == 1 && gear > 1)
            gear = 1;
        const float gears = car.gearRatio(gear) * car.axleRatio * (spin * share); // the engine speed with the clutch closed

        const float lowSpeed = car.launchSpeedLow, highSpeed = car.launchSpeedHigh, between = highSpeed - lowSpeed;
        const float redline = car.engine.redline;
        const float idleFrom = MulAdd(between, 0.200000003f, lowSpeed), idleTo = MulAdd(between, 0.00999999978f, lowSpeed);
        float fullFrom, fullTo;
        IF (car.noWheelspin == 0)
        {
            fullTo = MulAdd(between, 0.300000012f, lowSpeed);
            fullFrom = MulAdd(redline - highSpeed, 0.200000003f, highSpeed);
        }
        else
        {
            const float most = redline * 0.949999988f;
            fullFrom = fullTo = Clamp(car.launchSpeedHeld, Lower(highSpeed, most), Higher(highSpeed, most));
        }
        const float time = car.clutchTime;
        const float idle = Ramp(time, 0.0f, idleFrom, 1.5f, idleTo), full = Ramp(time, 0.0f, fullFrom, 1.5f, fullTo);
        const float target = MulAdd(full - idle, float(car.throttle) * 0.00392156886f, idle);
        IF (!(gears > target) || !(slip < 0.699999988f))
        {
            const float perRedline = 1.0f / redline;
            const float soon = MulAdd(car.engine.acceleration, 0.0399999991f, car.engine.speed) * perRedline; // in 0.04 s
            return MulSub(perRedline, target, soon) * 53.0f;
        }
        // the wheels have caught up: let it in
        IF (car.automatic == 1)
        {
            const uint32_t best = gearbox::GearFor(car);
            car.gearWanted = best;
            car.gear = best;
        }
        car.clutchTime = 0.0f;
        car.clutchMode = 6;
        return -car.clutchClosing;
    }
    IF (mode == 3)
        return car.clutchOpening;
    IF (mode == 6)
        return -car.clutchClosing;
    return 0.0f;
}
PHYSICS_MODEL(82666B38, Float, 0x0)
{
    ctx.f1.f64 = Rate(Car{ { base, ctx.r3.u32 } });
}
} // namespace clutch_pedal

namespace gauges
{
PHYSICS_BRANCHES
// The engine's torque and power, and each as a share of the most it has
static void Show(Car car, float torque, float acceleration)
{
    const Engine engine = car.engine;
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
    engine.torqueLeft = SubMul(torque, acceleration, engine.inertia);
    engine.powerShare = share(ofPower);
}
} // namespace gauges

// What a differential passes from its faster side to the slower: more under load, all it has from fullLockSpeed apart
static float Lock(Differential differential, float load, float apart)
{
    const float most = Ramp(load, 0.0f, differential.lockIdle, differential.fullLoad, differential.lockLoaded);
    return Ramp(apart, -differential.fullLockSpeed, -most, differential.fullLockSpeed, most);
}
// Slow wheels are made up to four times as heavy to turn: twice by Steadying, twice by the car's speed
static float SpeedScale(Car car) { return Ramp(Dot(car.velocity, car.velocity), 0.0f, 2.0f, 400.0f, 1.0f) * car.inertiaScale; }
static float WheelInertia(Wheel wheel, float scale)
{
    return wheel_inertia::Steadying(wheel) * (wheel.tyre.inertia + wheel.inertia) * scale;
}
// Both drivetrains save the caller's f27 here, and nothing overwrites it before the integration, whose Transform leaves
// it in the unused lane of the car's angular velocity (car+0x6C)
static void LeaveOnStack(const StackFrame& frame)
{
    lift::Store<uint64_t>(frame.base, frame.at + frame.size - 136, t_context->f27.u64);
}
// The brake and the tyre on a wheel, 100 Nm
static float Resisting(Car car, Wheel wheel)
{
    const float brake = brakes::Torque(car, wheel);
    return SubMul(brake, wheel.radius, wheel.forceForward);
}

namespace drivetrain
{
PHYSICS_BRANCHES
void Accelerate(Car car, Rates rates)
{
    const StackFrame frame(car.base, 336);
    LeaveOnStack(frame);
    const Wheel a = car.driveWheel(0), b = car.driveWheel(1), c = car.driveWheel(2), d = car.driveWheel(3);
    const Engine engine = car.engine;
    const Differential differential = car.differential;
    const float ratio = car.currentRatio(), final = differential.ratio;
    const float shaft = car.shaftInertia * car.inertiaScale, gears = car.gearInertia * car.inertiaScale;

    const float scale = SpeedScale(car);
    const float ia = WheelInertia(a, scale), ib = WheelInertia(b, scale), ic = WheelInertia(c, scale), id = WheelInertia(d, scale);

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

    const float lock = Lock(differential, load, a.spin - b.spin);
    const float half = load * 0.5f;
    const float ta = (Resisting(car, a) + half) - lock;
    const float tb = (Resisting(car, b) + lock) + half;
    // both wheels turn the shaft, so each one's torque speeds the other up:
    // (ia + r/4) a' + r/4 b' = ta and the same for b, solved
    const float whole = MulAdd(ib + ia, reflected, ib * ia * 4.0f);
    const float across = ta * reflected - tb * reflected, back = tb * reflected - ta * reflected;
    const float da = MulAdd(ta * ib, 4.0f, across) / whole;
    const float db = MulAdd(tb * ia, 4.0f, back) / whole;
    const float dc = Resisting(car, c) / ic;
    const float dd = Resisting(car, d) / id;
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
    rates.clutch = clutch_pedal::Rate(car);

    gauges::Show(car, torque, de);
}
PHYSICS_MODEL(8266AA18, None, 0x0)
{
    Accelerate(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } });
}
} // namespace drivetrain

namespace drivetrain_4wd
{
PHYSICS_BRANCHES
// Three differentials: one between the front and the rear, and one on each axle. Wheels a and b are the front axle's
void Accelerate(Car car, Rates rates)
{
    const StackFrame frame(car.base, 416);
    LeaveOnStack(frame);
    const Wheel a = car.driveWheel(0), b = car.driveWheel(1), c = car.driveWheel(2), d = car.driveWheel(3);
    const Engine engine = car.engine;
    const Differential front = car.frontDifferential, rear = car.rearDifferential;
    const float ratio = car.currentRatio(), toFront = front.ratio, toRear = rear.ratio;
    const float shaft = car.shaftInertia * car.inertiaScale;
    float gears = car.gearInertia * car.inertiaScale;
    const float scale = SpeedScale(car);
    const float ia = WheelInertia(a, scale), ib = WheelInertia(b, scale), ic = WheelInertia(c, scale), id = WheelInertia(d, scale);

    const float throttleCut = car.throttleCut;
    float torque = engine_torque::Torque(car);
    torque = MulAdd(-torque, throttleCut, torque);
    float passed;
    IF (car.declutched == 0)
    {
        passed = torque;
        gears = MulAdd(ratio * ratio, engine.inertia, gears);
    }
    else
        passed = clutch::Torque(car, torque);
    const float geared = car.gearEfficiency * ratio * passed;
    const float load = car.axleRatio * geared;

    const float frontLock = Lock(front, load, a.spin - b.spin);
    const float ta = Resisting(car, a) - frontLock, tb = Resisting(car, b) + frontLock;
    const float rearLock = Lock(rear, load, c.spin - d.spin);
    const float tc = Resisting(car, c) - rearLock, td = Resisting(car, d) + rearLock;
    // the axles' speeds, with wheels of different sizes evened out
    const float apart = MulSub((a.spin + b.spin) * 0.5f, c.perRadius * a.radius, (d.spin + c.spin) * 0.5f);
    const float centreLock = Lock(car.centreDifferential, load, apart) * 2.0f;
    const float frontDrive = MulAdd(geared * toFront, 0.25f, -centreLock * 0.5f);
    const float rearDrive = MulAdd(geared * toRear, 0.25f, centreLock * 0.5f);

    // every wheel turns the gears, and so all the others: four equations for the four accelerations
    const float turned = MulAdd(shaft, 0.25f, gears * 0.0625f);
    const float ff = turned * toFront * toFront, rr = turned * toRear * toRear;
    const float fr = gears * toRear * toFront * 0.0625f;
    const float matrix[16] = { ia + ff, ff, fr, fr, //
                               ff, ib + ff, fr, fr, //
                               fr, fr, ic + rr, rr, //
                               fr, fr, rr, id + rr };
    const float torques[4] = { frontDrive + ta, frontDrive + tb, tc + rearDrive, td + rearDrive };
    for (uint32_t i = 0; i < 16; i++)
        lift::Store<float>(car.base, frame.at + 112 + i * 4, matrix[i]);
    for (uint32_t i = 0; i < 4; i++)
        lift::Store<float>(car.base, frame.at + 96 + i * 4, torques[i]);
    lift::VSet(t_context->v1.u8, lift::LoadV(car.base, frame.at + 96));
    t_context->r4.u64 = frame.at + 112;
    CallGame(sub_82572AF8, car.base, frame.at + 96); // (solves it)
    const auto turn = [&](uint32_t i) { return lift::Load<float>(car.base, frame.at + 96 + i * 4); };

    float de;
    IF (car.declutched == 0)
        de = MulAdd((turn(3) + turn(2)) * toRear, 0.5f, (turn(1) + turn(0)) * toFront * 0.5f) * 0.5f * ratio;
    else
        de = (torque - passed) / engine.inertia;
    rates.setWheelSpin(car.wheelIndex(a), turn(0));
    rates.setWheelSpin(car.wheelIndex(b), turn(1));
    rates.setWheelSpin(car.wheelIndex(c), turn(2));
    rates.setWheelSpin(car.wheelIndex(d), turn(3));
    rates.engine = de;
    rates.clutch = clutch_pedal::Rate(car);
    gauges::Show(car, torque, de);
}
PHYSICS_MODEL(8266AEB8, None, 0x0)
{
    Accelerate(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } });
}
} // namespace drivetrain_4wd
} // namespace physics

PHYSICS_REPLACE(8265F878, physics::engine_map)
PHYSICS_REPLACE(826600B0, physics::coasting_throttle)
PHYSICS_REPLACE(82667AF0, physics::brake_speed)
PHYSICS_REPLACE(8265F948, physics::engine_torque)
PHYSICS_REPLACE(82666A68, physics::clutch)
PHYSICS_REPLACE(826698B0, physics::brakes)
PHYSICS_REPLACE(826617E0, physics::wheel_inertia)
PHYSICS_REPLACE(82666B38, physics::clutch_pedal)
PHYSICS_REPLACE(8266AA18, physics::drivetrain)
PHYSICS_REPLACE(8266AEB8, physics::drivetrain_4wd)
