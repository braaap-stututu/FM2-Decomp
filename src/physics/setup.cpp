// Setting a car up (the game's 826584A8 for a new one, 82658358 for one already on the track): from what the database and
// the tuning say of it (car_data.h) to the numbers the physics runs on (car.h). This file has everything but the body
// (setup_body.cpp), the engine (setup_engine.cpp), the wheels and the suspension (setup_wheels.cpp) and the tyres
// (tyre_tables.cpp).
//
// Worth knowing: the brakes, the steering's limit at speed, the automatic gearbox's shift points and the springs' rest
// are not data. They are worked out here, from the car as it then is, so they follow its tyres, wings, weight and gears.
#include "physics/car_data.h"
#include "physics/forces.h"
#include "physics/solve.h"

#include "ppc_recomp_shared.h"

#include <cfloat>

namespace physics
{
static float Cos(uint8_t* base, float x) { return CallGame(sub_8242DAC8, base, 0, x); }
static void Clear(uint8_t* base, uint32_t at, uint32_t bytes)
{
    for (uint32_t i = 0; i < bytes; i += 4)
        lift::Store<uint32_t>(base, at + i, 0);
}

namespace fragility_fit
{
PHYSICS_BRANCHES
static void Fit(Fragility to, Fragility from, float share)
{
    to.worksNew = from.worksNew;
    to.worksBroken = MulAdd(from.worksBroken - from.worksNew, share, from.worksNew);
    to.hitFrom = from.hitFrom * kMph;
    to.hitTo = from.hitTo * kMph;
    to.breaksFrom = from.breaksFrom;
    to.breaksTo = from.breaksTo;
    to.uneven = from.uneven;
    to.chanceHit0 = from.chanceHit0 * kMph;
    to.chanceHit1 = from.chanceHit1 * kMph;
    to.chance0 = from.chance0;
    to.chance1 = from.chance1;
}
PHYSICS_MODEL(82653DB8, None, 0x0)
{
    Fit(Arg<Fragility>(base, ctx.r3), Arg<Fragility>(base, ctx.r4), float(ctx.f1.f64));
}
} // namespace fragility_fit
void FitFragility(Fragility to, Fragility from, uint32_t damage)
{
    fragility_fit::Fit(to, from, damage == Realism::Full ? 1.0f : 0.5f);
}

namespace steering_fit
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 144);
    // two sliders the menus don't have: from half to twice, 1 in the middle
    const auto factor = [&](float slider) { return CallGame(sub_8242F278, car.base, 0, 2.0f, MulSub(slider, 2.0f, 1.0f)); };
    const float speed = factor(data.tuning.steerSpeed), amount = factor(data.tuning.steerAmount);
    car.steerMost = data.steerMost * kDegrees;
    car.steerWheelMost = data.steerWheelMost * kDegrees;
    car.steerSpeedMost = data.steerSpeeds[0] * kDegrees * speed;
    car.steerSpeedBack = data.steerSpeeds[1] * kDegrees * speed;
    car.steerSpeedSliding = data.steerSpeeds[2] * kDegrees * speed;
    car.steerSpeedExtra = data.steerSpeeds[3] * kDegrees * speed;
    car.steerSpeedTime = data.steerSpeedTime;
    car.steerGees = data.steerGees * amount;
    car.steerAngleLeast = data.steerAngleLeast * kDegrees;
    car.steerSlowSpeed = data.steerSlowSpeed * kMph;
    car.steerFastSpeed = data.steerFastSpeed * kMph;
    car.steerFastShare = data.steerFastShare;
    car.torqueSteerLeft = data.torqueSteerLeft;
    car.torqueSteerRight = data.torqueSteerRight;
    const Fragility damage = car.steeringDamage;
    FitFragility(damage, data.steeringDamage, data.damage);
    damage.worksNew = damage.worksNew * kDegrees;
    damage.worksBroken = damage.worksBroken * kDegrees;
}
PHYSICS_MODEL(82653E38, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - Car::kSteering } }, Arg<CarData>(base, ctx.r4));
}
} // namespace steering_fit

namespace gearbox_fit
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const Settings s(car.base);
    car.gearInertia = data.gearInertia * 0.01f;
    uint32_t automatic = data.automatic;
    IF (automatic > 1)
        automatic = 1;
    car.automatic = int32_t(automatic);
    car.shifting = data.shifting;
    car.gears = data.gears;
    car.setGearRatio(0, data.gear[0]);
    IF (data.gears <= 1)
        return;
    for (uint32_t gear = 1; gear < data.gears; gear++)
        car.setGearRatio(gear, Between(s.TuneGearRatioMin, s.TuneGearRatioMax, data.tuning.gear[gear]));
}
PHYSICS_MODEL(82656648, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - 0xC64 } }, Arg<CarData>(base, ctx.r4));
}
} // namespace gearbox_fit

namespace differentials_fit
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 144);
    const Settings s(car.base);
    const Tuning tuning = data.tuning;
    car.axleRatio = Between(s.TuneFinalDriveRatioMin, s.TuneFinalDriveRatioMax, tuning.finalDrive);
    car.rearSplit = MulAdd(1.0f - tuning.torqueSplit, s.TuneDiffTorqueSplitMax - s.TuneDiffTorqueSplitMin, s.TuneDiffTorqueSplitMin);
    const auto axle = [&](Differential to, CarData::Lock from, AxleTuning slider)
    {
        const float loaded = Between(s.TuneLSDTorqueMin, s.TuneLSDTorqueMax, slider.slider[AxleTuning::LockLoaded]);
        const float idle = Between(s.TuneLSDTorqueMin, s.TuneLSDTorqueMaxDecel, slider.slider[AxleTuning::LockIdle]);
        to.fullLockSpeed = from.fullSpeed * kRpm;
        to.fullLoad = from.fullLoad * 0.01f;
        to.lockLoaded = loaded * 0.01f;
        to.lockIdle = idle * 0.01f;
    };
    const Differential front = car.frontDifferential, rear = car.rearDifferential, centre = car.centreDifferential;
    axle(front, data.frontLock, tuning.front);
    axle(rear, data.rearLock, tuning.rear);
    centre.fullLockSpeed = data.centreLock.fullSpeed * kRpm; // (the centre one can't be tuned but for its split)
    centre.lockLoaded = data.centreLock.loaded * 0.01f;
    centre.lockIdle = data.centreLock.idle * 0.01f;
    centre.fullLoad = data.centreLock.fullLoad * 0.01f;
    IF (data.driven < Drive::AllWheels)
        front.ratio = rear.ratio = float(car.axleRatio);
    else
    {
        IF (data.driven != Drive::AllWheels)
            return;
        // The centre differential gives both axles the same torque; the split is made by gearing each axle after it.
        // Tyres of different sizes are allowed for, so that all four roll freely at the same speed only at the split
        // that fits them
        const float ratio = car.axleRatio, split = car.rearSplit;
        const float frontRadius = data.frontTyre.radius(), rearRadius = data.rearTyre.radius();
        const float ofRear = frontRadius * split;
        const float sum = SubMul(ofRear + rearRadius, rearRadius, split);
        front.ratio = (split - 1.0f) * rearRadius * ratio * -2.0f / sum;
        rear.ratio = ofRear * ratio * 2.0f / sum;
    }
    centre.ratio = 1.0f;
}
PHYSICS_MODEL(82654C58, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - 0xCF0 } }, Arg<CarData>(base, ctx.r4));
}
} // namespace differentials_fit

namespace drive_fit
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 96);
    car.driven = data.driven;
    const auto drives = [&](uint32_t differential, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        lift::Store<uint32_t>(car.base, car.at + 0xD60, differential);
        const uint32_t order[4] = { a, b, c, d };
        for (uint32_t i = 0; i < 4; i++)
            lift::Store<uint32_t>(car.base, car.at + 0xD50 + i * 4, car.wheel(order[i]).at);
    };
    IF (data.driven == Drive::FrontWheels)
        drives(car.frontDifferential.at, 0, 1, 2, 3);
    else IF (data.driven == Drive::RearWheels)
        drives(car.rearDifferential.at, 2, 3, 0, 1);
    else IF (data.driven == Drive::AllWheels)
        drives(0, 0, 1, 2, 3);
    car.clutchOpening = 1.0f / AtLeast(data.clutchOpenTime, 0.001f);
    car.clutchClosing = 1.0f / AtLeast(data.clutchCloseTime, 0.001f);
    car.shiftLength = data.shiftTime;
    car.gearEfficiency = data.torqueScale;
    FitFragility(car.gearboxDamage, data.gearboxDamage, data.damage);
    FitFragility(car.shaftDamage, data.shaftDamage, data.damage);
}
PHYSICS_MODEL(82654E88, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r5));
}
} // namespace drive_fit

namespace bars_fit
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 96);
    const auto bar = [&](AntiRollBar to, SpringSource from, AxleTuning slider, uint32_t left)
    {
        lift::Store<uint32_t>(car.base, to.at, car.wheel(left).at);
        lift::Store<uint32_t>(car.base, to.at + 4, car.wheel(left + 1).at);
        to.rate = Between(from.barLeast, from.barMost, slider.slider[AxleTuning::AntiRoll]) * car.mass;
        to.damping = from.barDamping * car.mass;
    };
    bar(car.frontBar, data.frontSprings, data.tuning.front, 0);
    bar(car.rearBar, data.rearSprings, data.tuning.rear, 2);
    car.frontArmed = data.frontSprings.armed;
    car.rearArmed = data.rearSprings.armed;
    FitFragility(car.tyreDamage, data.tyreDamage, data.damage);
    FitFragility(car.brakeDamage, data.brakeDamage, data.damage);
    FitFragility(car.suspensionDamage, data.suspensionDamage, data.damage);
}
PHYSICS_MODEL(82655018, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r5));
}
} // namespace bars_fit

namespace options_fit
{
PHYSICS_BRANCHES
// Assists, options, and the hidden help
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 128);
    const Settings s(car.base);
    const Tuning tuning = data.tuning;
    car.absSlipAI = data.absSlipAI;
    car.absReapply = data.absReapply;
    car.absSlipFront = data.absSlips[0];
    car.absSlipFrontTurned = data.absSlips[1];
    car.absSlipRear = data.absSlips[2];
    car.absSlipRearTurned = data.absSlips[3];
    car.tractionSlip = Between(s.TuneTCSSlipDefMin, s.TuneTCSSlipDefMax, tuning.tractionTakeoff);
    car.tractionSlipFast = Between(s.TuneTCSSlipDefMin, s.TuneTCSSlipDefMax, tuning.tractionMoving);
    car.stabilityAngle = data.stabilityAngle;
    car.stabilityAngleFull = data.stabilityAngleFull;
    car.stabilityScale = Between(s.TuneSTMScaleMin, s.TuneSTMScaleMax, tuning.stability);
    car.frontTrack = (data.frontSpacers + data.frontTrack) - data.frontTyre.widthMetres();
    car.rearTrack = (data.rearSpacers + data.rearTrack) - data.rearTyre.widthMetres();
    car.wheelbase = data.wheelbase;
    car.frontWeight = data.frontWeight;
    car.brakeGripScale = data.brakeGripScale;
    car.absFitted = int32_t(data.abs);
    car.tractionFitted = int32_t(data.traction);
    car.stabilityFitted = int32_t(data.stability);
    uint32_t damage = data.damage, wear = data.tyreWear;
    IF (damage > Realism::Full)
        damage = Realism::Full;
    car.damageKind = int32_t(damage);
    IF (wear > Realism::Full)
        wear = Realism::Full;
    car.tyreSimulation = wear;
    for (uint32_t i = 0; i < 4; i++)
        car.modelRest[i] = data.modelRest[i];
    // (the two limits are given as how fast the car may be made to turn)
    const float yawInertia = lift::Load<float>(car.base, car.at + Car::kInertia + 0x14);
    car.yawFactor = data.yawFactor;
    car.yawFactorAgainst = data.yawFactorAgainst;
    car.yawMost = data.yawMost * kDegrees * yawInertia;
    car.yawMostAgainst = data.yawMostAgainst * kDegrees * yawInertia;
    car.rearHold = data.rearHold;
    car.rearHoldSlip = data.rearHoldSlip;
    car.rearHoldSlipNone = data.rearHoldSlipNone;
    car.rearHoldSteer = data.rearHoldSteer * kDegrees;
    car.rearHoldSteerNone = data.rearHoldSteerNone * kDegrees;
}
PHYSICS_MODEL(82656750, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r5));
}
} // namespace options_fit

namespace wing_lever
{
PHYSICS_BRANCHES
static float At(AeroSource wing, AeroSource other, float slider)
{
    AeroSource::Lever table = wing.leverBoth;
    IF (other.fitted == 0)
        table = wing.leverAlone;
    IF (slider < table.slider[1])
        return Ramp(slider, table.slider[0], table.lever[0], table.slider[1], table.lever[1]);
    return Ramp(slider, table.slider[1], table.lever[1], table.slider[2], table.lever[2]);
}
PHYSICS_MODEL(82656170, Float, 0x0)
{
    ctx.f1.f64 = At(Arg<AeroSource>(base, ctx.r3), Arg<AeroSource>(base, ctx.r4), float(ctx.f1.f64));
}
} // namespace wing_lever

namespace aero_fit
{
PHYSICS_BRANCHES
// 100 N per (m/s)^2 from kg at 150 mph. (Every upgrade's own effect on the drag is a factor: partsDrag)
static float PerSpeedSquared(float kg)
{
    return float(double(kg * 0.01f) * 9.806650161743164 * 0.0002223948516610489);
}
static void Fit(Car car, CarData data)
{
    uint8_t* const base = car.base;
    const StackFrame frame(base, 176);
    car.bodyDrag = PerSpeedSquared(data.bodyDrag[0]) * data.partsDrag * data.dragScale;
    car.bodyDragVertical = PerSpeedSquared(data.bodyDrag[1]);
    car.bodyDragSideFront = PerSpeedSquared(data.bodyDrag[2]);
    car.bodyDragSideRear = PerSpeedSquared(data.bodyDrag[3]);
    car.bodyDownforceFront = PerSpeedSquared(data.bodyDownforceFront);
    car.bodyDownforceRear = PerSpeedSquared(data.bodyDownforceRear);
    car.bodyZeroDownforce = Cos(base, data.bodyZeroDownforce * kDegrees);
    car.gustScale = data.partsGusts * data.gustScale;
    const auto wing = [&](AeroPart to, AeroSource from, AeroSource other, float slider, float forward)
    {
        lift::Store<float>(base, to.at, 0.0f);
        lift::Store<float>(base, to.at + 4, 0.0f);
        lift::Store<float>(base, to.at + 8, forward);
        to.drag = PerSpeedSquared(Between(from.dragLeast, from.dragMost, slider));
        to.dragSide = PerSpeedSquared(from.dragSide);
        to.downforce = PerSpeedSquared(Between(from.downforceLeast, from.downforceMost, slider));
        to.zeroDownforce = Cos(base, from.zeroDownforce * kDegrees);
        to.lever = wing_lever::At(from, other, slider);
    };
    const float wheelbase = data.wheelbase, weight = data.frontWeight;
    wing(car.frontAero, data.frontAero, data.rearAero, data.tuning.frontDownforce, MulSub(wheelbase, 0.5f, (weight - 0.5f) * wheelbase));
    wing(car.rearAero, data.rearAero, data.frontAero, data.tuning.rearDownforce, -(wheelbase * weight));
    FitFragility(car.bodyDamage, data.bodyDamage, data.damage);
    FitFragility(car.frontWingDamage, data.frontWingDamage, data.damage);
    FitFragility(car.rearWingDamage, data.rearWingDamage, data.damage);
    car.limitsSpringLoad = data.limitsSpringLoad;
    car.springLoadFrom = data.springLoadFrom;
    car.springLoadTo = data.springLoadTo;
}
PHYSICS_MODEL(82656950, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - 0x1030 } }, Arg<CarData>(base, ctx.r4));
}
} // namespace aero_fit

namespace zones_fit
{
PHYSICS_BRANCHES
// The seven zones damage.cpp works with, from the size of the body: x, y and z are half its width, height and length
static void Fit(Car car)
{
    const auto zone = [&](uint32_t i, Vector centre, Vector inner, Vector outer)
    {
        const uint32_t at = car.at + 0x38C0 + i * 0x30;
        const Vector parts[3] = { centre, inner, outer };
        for (uint32_t k = 0; k < 3; k++)
            lift::StoreV(car.base, (at + k * 0x10) & ~0xFu, parts[k].v);
    };
    const float x = car.half[0], y = car.half[1], z = car.half[2];
    const float middleX = car.middle[0], middleY = car.middle[1], middleZ = car.middle[2];
    const float all = car.reach * 2.0f, beyond = car.reach * 3.0f;
    zone(0, Point(0.0f, 0.0f, 0.0f), Point(all, all, all), Point(beyond, beyond, beyond)); // the gearbox: every hit counts
    const Vector inner = Point(x + 1.0f, y + 1.0f, z * 0.9f), outer = Point(x + 2.0f, y + 2.0f, z * 1.1f);
    zone(1, Point(middleX, middleY, z + middleZ), inner, outer); // the front and the rear
    zone(2, Point(middleX, middleY, middleZ - z), inner, outer);
    // the wheels, 3 to 6: at the car's four lower corners, each as long as half the wheelbase or a little less
    const float right = x + middleX, left = middleX - x, low = middleY - y;
    const auto wheel = [&](uint32_t i, float side, float length)
    {
        zone(3 + i, Point(side, low, car.wheel(i).placeForward), Point(x * 0.9f, y * 1.25f, length * 0.45f), Point(x * 1.1f, y * 1.5f, length * 0.55f));
    };
    const float lengthLeft = car.wheel(0).placeForward - car.wheel(3).placeForward;
    const float lengthRight = car.wheel(1).placeForward - car.wheel(2).placeForward;
    wheel(0, left, lengthLeft);
    wheel(1, right, lengthRight);
    wheel(2, right, lengthRight);
    wheel(3, left, lengthLeft);
}
PHYSICS_MODEL(82655210, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3));
}
} // namespace zones_fit

namespace two_ramps
{
PHYSICS_BRANCHES
static float At(float x, float x0, float x1, float x2, float y0, float y1, float y2)
{
    IF (x > x1)
        return Ramp(x, x1, y1, x2, y2);
    return Ramp(x, x0, y0, x1, y1);
}
PHYSICS_MODEL(82653D20, Float, 0x0)
{
    ctx.f1.f64 = At(float(ctx.f1.f64), float(ctx.f2.f64), float(ctx.f3.f64), float(ctx.f4.f64), float(ctx.f5.f64), float(ctx.f6.f64), float(ctx.f7.f64));
}
} // namespace two_ramps

// How hard this car can brake or corner at a speed, on a dry road with its wings as they are (m/s^2): the game works it out
// from the tyres' tables (826609F0, 82660BC8). front and rear: where to put each axle's force, or 0
static float MostBraking(Car car, float speed, uint32_t front = 0, uint32_t rear = 0)
{
    t_context->r5.u64 = front, t_context->r6.u64 = rear;
    return CallGame(sub_82660BC8, car.base, car.at + 0x4E0, speed);
}
static float MostCornering(Car car, float speed)
{
    t_context->r5.u64 = 0, t_context->r6.u64 = 0;
    return CallGame(sub_826609F0, car.base, car.at + 0x4E0, speed);
}

namespace brakes_fit
{
PHYSICS_BRANCHES
// The brakes are made to fit the car: what the tyres can hold at 80 or 200 mph, whichever is more, shared between the axles
// as they can hold it at 80. That times the pressure slider's factor: 1.67 in the middle, 0 and 4 at its ends
static void Fit(Car car, CarData data)
{
    constexpr float k50Mph = 22.352f, k80Mph = 35.7632f, k200Mph = 89.408f, kPerGravity = 0.10197162f;
    const StackFrame frame(car.base, 224);
    const Settings s(car.base);
    const float at80 = MostBraking(car, k80Mph, frame.at + 80, frame.at + 84), at200 = MostBraking(car, k200Mph);
    const float ofFront = lift::Load<float>(car.base, frame.at + 80), ofRear = lift::Load<float>(car.base, frame.at + 84);
    const float bias = data.tuning.brakeBias * 2.0f; // 1 in the middle: as the tyres would have it
    const float share = Clamp(ofFront / (ofFront + ofRear), 0.05f, 0.95f);
    const float best = Higher(at80, at200), strength = best * kPerGravity;
    const float pressure = two_ramps::At(data.tuning.brakePressure, 0.0f, 0.5f, 1.0f, 0.0f, 1.6666666f, 4.0f);
    const float rear = (1.0f - share) * strength * 2.0f * (2.0f - bias) * pressure;
    const float front = share * strength * 2.0f * pressure * bias;
    car.wheel(2).brakeStrength = car.wheel(3).brakeStrength = rear;
    car.wheel(0).brakeStrength = car.wheel(1).brakeStrength = front;
    const float hand = MostBraking(car, k50Mph) * kPerGravity;
    car.wheel(0).handbrakeStrength = car.wheel(1).handbrakeStrength = 0.0f;
    car.wheel(2).handbrakeStrength = Between(s.TuneHandbrakePressureMin, s.TuneHandbrakePressureMax, data.tuning.handbrake) * hand;
    car.wheel(3).handbrakeStrength = Between(s.TuneHandbrakePressureMin, s.TuneHandbrakePressureMax, data.tuning.handbrake) * hand;

    // and as the wings press less at lower speeds, less of that strength is used there
    const float most = AtLeast(best, 0.0001f);
    const SmoothCurve bySpeed = car.brakeBySpeed;
    bySpeed.last = k200Mph;
    bySpeed.count = 10;
    bySpeed.perStep = 0.100662135f;
    for (uint32_t i = 0; i < bySpeed.count; i++)
    {
        const float speed = float(i) / bySpeed.perStep;
        bySpeed.value[i] = MostBraking(car, Select(0.01f - speed, 0.01f, speed)) / most;
    }
}
PHYSICS_MODEL(82654368, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace brakes_fit

namespace steer_limit_fit
{
PHYSICS_BRANCHES
// The most the wheels turn at each speed: what sends the car round the tightest circle its tyres can hold there (v^2 / g), times
// steerGees
static void Fit(Car car)
{
    const StackFrame frame(car.base, 160);
    const SmoothCurve best = car.steerBest;
    best.count = 32;
    best.last = 67.056f; // 150 mph
    best.perStep = 0.46230018f;
    for (uint32_t i = 0; i < best.count; i++)
    {
        const float at = float(i) / best.perStep, speed = Select(0.01f - at, 0.01f, at);
        const float cornering = MostCornering(car, speed);
        const float angle = Atan(car.steerGees * car.wheelbase * cornering / (speed * speed));
        const float least = car.steerAngleLeast, most = car.steerMost;
        best.value[i] = Clamp(angle, Lower(least, most), Higher(least, most));
    }
}
PHYSICS_MODEL(82654010, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3));
}
} // namespace steer_limit_fit

namespace shift_points_fit
{
PHYSICS_BRANCHES
// The engine speeds the automatic gearbox changes at: up as soon as the next gear would give at least as much power (from
// half the redline on, in hundredths), and down a safe way below where that gear was left
static void Fit(Car car)
{
    const StackFrame frame(car.base, 224);
    const Settings s(car.base);
    const Engine engine = car.engine;
    const auto power = [&](float speed) { return CallGame(sub_8265F878, car.base, engine.at, 1.0f, speed) * speed; };
    for (uint32_t gear = 0; gear < car.gears; gear++)
    {
        car.setGearSpeedUp(gear, engine.redline);
        IF (gear != 0 && gear != car.gears - 1)
        {
            const float half = engine.redline * 0.5f, rest = engine.redline - half;
            for (uint32_t i = 0; i < 100; i++)
            {
                const float speed = MulAdd(float(i) * 0.01010101f, rest, half);
                const float next = car.gearRatio(gear + 1) / car.gearRatio(gear) * speed;
                const float now = power(speed);
                IF (!(power(next) < now))
                {
                    car.setGearSpeedUp(gear, speed);
                    break;
                }
            }
        }
        IF (gear <= 1)
        {
            car.setGearSpeedDown(gear, 0.0f);
            continue;
        }
        const float ratio = car.gearRatio(gear), below = car.gearRatio(gear - 1);
        IF (ratio < below && ratio > 0.001f)
            car.setGearSpeedDown(gear, ratio / below * car.gearSpeedUp(gear - 1) * s.FullThrottleShiftDownSafetyScale);
        else
            car.setGearSpeedDown(gear, engine.redline * 0.5f);
    }
}
PHYSICS_MODEL(82654130, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3));
}
} // namespace shift_points_fit

namespace clearance_fit
{
PHYSICS_BRANCHES
// The spheres the car collides with: none may come nearer to the ground than the car's lowest possible ride leaves room for
static void Fit(Car car, CarData data)
{
    const Settings s(car.base);
    float lowest = FLT_MAX;
    for (uint32_t i = 0; i < 4; i++)
        lowest = Lower(lowest, car.wheel(i).rideHeight);
    const float raisedFront = car.wheel(0).rideHeight - data.frontSprings.heightStandard;
    const float raisedRear = car.wheel(2).rideHeight - data.rearSprings.heightStandard;
    const float room = Lower(raisedFront, raisedRear) + s.CarCollSphereMinDistAboveGround;
    for (uint32_t i = 0; i < car.spheres; i++)
    {
        const float height = car.sphereHeight(i);
        const float under = data.centreHeight + height + lowest - car.sphereRadius(i);
        IF (under < room)
            car.setSphereHeight(i, (room - under) + height);
    }
    FitSpheresBox(car);
}
PHYSICS_MODEL(826542B0, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace clearance_fit

// ---- a new car: the same, on a clean sheet ----------------------------------------------------------------------------
namespace new_steering
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    Clear(car.base, car.at + Car::kSteering, 0x140);
    steering_fit::Fit(car, data);
    car.steeringBroken = 0.0f;
    car.steerOffset = car.steeringDamage.worksNew;
}
PHYSICS_MODEL(82653FB0, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - Car::kSteering } }, Arg<CarData>(base, ctx.r4));
}
} // namespace new_steering

namespace new_engine
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    const Settings s(car.base);
    const Engine engine = car.engine;
    Clear(car.base, engine.at, 0x62C);
    FitEngine(car, data);
    engine.speed = car.idleSpeed + 0.1f;
    engine.wear = 0.0f;
    engine.health = car.engineDamage.worksNew;
    const float fuel = Between(s.TuneGasTankFillMin, s.TuneGasTankFillMax, data.tuning.fuel) * car.tank;
    car.fuelStart = fuel;
    engine.fuel = fuel;
}
PHYSICS_MODEL(82654BC8, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace new_engine

namespace new_gearbox
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    Clear(car.base, car.at + 0xC64, 0x88);
    gearbox_fit::Fit(car, data);
    car.shiftRatio = car.gearRatio(1);
    car.gear = 1;
    car.gearWanted = 1;
}
PHYSICS_MODEL(826566F0, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - 0xC64 } }, Arg<CarData>(base, ctx.r4));
}
} // namespace new_gearbox

namespace new_differentials
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    Clear(car.base, car.at + 0xCF0, 0x44);
    differentials_fit::Fit(car, data);
}
PHYSICS_MODEL(82654E38, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - 0xCF0 } }, Arg<CarData>(base, ctx.r4));
}
} // namespace new_differentials

namespace new_drive
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    Clear(car.base, car.at + 0xD34, 0x98);
    drive_fit::Fit(car, data);
    car.gearboxBroken = 0.0f;
    car.shiftScale = car.gearboxDamage.worksNew;
    car.shaftBroken = 0.0f;
    car.inertiaScale = car.shaftDamage.worksNew;
}
PHYSICS_MODEL(82654FB8, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r5));
}
} // namespace new_drive

namespace new_bars
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    Clear(car.base, car.at + 0xDCC, 0xAC);
    bars_fit::Fit(car, data);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        wheel.brakeBroken = 0.0f;
        wheel.brakeHealth = car.brakeDamage.worksNew;
        wheel.damperBroken = 0.0f;
        wheel.damperHealth = car.suspensionDamage.worksNew;
    }
}
PHYSICS_MODEL(82655148, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r5));
}
} // namespace new_bars

namespace new_aero
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    Clear(car.base, car.at + 0x1030, 400);
    aero_fit::Fit(car, data);
    car.bodyBroken = 0.0f;
    car.bodyAeroScale = car.bodyDamage.worksNew;
    car.frontWingBroken = 0.0f;
    car.frontDownforceScale = car.frontWingDamage.worksNew;
    car.rearWingBroken = 0.0f;
    car.rearDownforceScale = car.rearWingDamage.worksNew;
    car.draftFrontDrag = car.draftBodyDrag = car.draftRearDrag = 1.0f; // no slipstream
    car.draftFrontDownforce = car.draftRearDownforce = 1.0f;
}
PHYSICS_MODEL(82656C60, None, 0x0)
{
    Fit(Car{ { base, ctx.r3.u32 - 0x1030 } }, Arg<CarData>(base, ctx.r4));
}
} // namespace new_aero

namespace new_wheels
{
PHYSICS_BRANCHES
static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 112);
    const Settings s(car.base);
    Clear(car.base, car.wheel(0).at, 4 * 0x3C0);
    FitWheels(car, data);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float slider = (i < 2 ? data.tuning.front : data.tuning.rear).slider[AxleTuning::Pressure];
        const float pressure = Between(s.TuneTirePressureMin, s.TuneTirePressureMax, slider);
        wheel.spring = wheel.travelTop;
        constexpr float kWarm = 120.0f; // F
        wheel.coldTemperature = kWarm;
        wheel.treadLeft = wheel.treadMiddle = wheel.treadRight = kWarm;
        wheel.gripSide = wheel.gripForward = 1.0f;
        wheel.loadScale = 1.0f;
        wheel.judderWay = 1.0f;
        wheel.coldPressure = pressure;
        wheel.pressure = pressure;
    }
    for (uint32_t i = 0; i < 4; i++)
        geometry::Place(car, i);
}
PHYSICS_MODEL(82657BA0, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace new_wheels

// ---- all of it ----------------------------------------------------------------------------------------------------------
namespace setup
{
PHYSICS_BRANCHES
// The player's sliders as they were saved, none of them past its end; then every one filled in
static void Tune(CarData data, const StackFrame& frame)
{
    const Tuning tuning = data.tuning;
    for (uint32_t i = 0; i < Tuning::kCount; i++)
        IF (tuning.all[i] > 1.0001f)
            tuning.all[i] = 1.0f;
    const Tuning saved{ { frame.base, frame.at + 80 } };
    for (uint32_t i = 0; i < Tuning::kCount; i++)
        saved.all[i] = tuning.all[i];
    FillTuning(data, saved);
}
// The order matters: each step uses what the ones before it worked out
static void Finish(Car car, CarData data)
{
    zones_fit::Fit(car);
    brakes_fit::Fit(car, data);
    steer_limit_fit::Fit(car);
    shift_points_fit::Fit(car);
    clearance_fit::Fit(car, data);
}
static void New(Car car, CarData data)
{
    const StackFrame frame(car.base, 304);
    Tune(data, frame);
    FitNewBody(car, data);
    new_steering::Fit(car, data);
    new_engine::Fit(car, data);
    Clear(car.base, car.at + 0xC50, 16); // the clutch: closed
    car.clutchLeast = data.clutchTorque * 0.01f;
    new_gearbox::Fit(car, data);
    car.shaftInertia = data.shaftInertia * 0.01f;
    new_differentials::Fit(car, data);
    new_wheels::Fit(car, data);
    new_drive::Fit(car, data);
    new_bars::Fit(car, data);
    Clear(car.base, car.at + 0xE80, 432);
    options_fit::Fit(car, data);
    new_aero::Fit(car, data);
    car.pedals = 0;
    car.steerWord = 0;
    car.clutchMode = ClutchMode::Idling;
    Finish(car, data);
    car.driveGrip = car.wheel(0).tyre.driveGripFast;
}
PHYSICS_MODEL(826584A8, None, 0x0)
{
    New(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace setup

namespace setup_again
{
PHYSICS_BRANCHES
static void Refit(Car car, CarData data)
{
    const StackFrame frame(car.base, 288);
    setup::Tune(data, frame);
    FitBody(car, data);
    steering_fit::Fit(car, data);
    FitEngine(car, data);
    car.clutchLeast = data.clutchTorque * 0.01f;
    gearbox_fit::Fit(car, data);
    car.shaftInertia = data.shaftInertia * 0.01f;
    differentials_fit::Fit(car, data);
    FitWheels(car, data);
    drive_fit::Fit(car, data);
    bars_fit::Fit(car, data);
    options_fit::Fit(car, data);
    aero_fit::Fit(car, data);
    setup::Finish(car, data);
}
PHYSICS_MODEL(82658358, None, 0x0)
{
    Refit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace setup_again
} // namespace physics

PHYSICS_REPLACE(82653DB8, physics::fragility_fit)
PHYSICS_REPLACE(82653E38, physics::steering_fit)
PHYSICS_REPLACE(82656648, physics::gearbox_fit)
PHYSICS_REPLACE(82654C58, physics::differentials_fit)
PHYSICS_REPLACE(82654E88, physics::drive_fit)
PHYSICS_REPLACE(82655018, physics::bars_fit)
PHYSICS_REPLACE(82656750, physics::options_fit)
PHYSICS_REPLACE(82656170, physics::wing_lever)
PHYSICS_REPLACE(82656950, physics::aero_fit)
PHYSICS_REPLACE(82655210, physics::zones_fit)
PHYSICS_REPLACE(82653D20, physics::two_ramps)
PHYSICS_REPLACE(82654368, physics::brakes_fit)
PHYSICS_REPLACE(82654010, physics::steer_limit_fit)
PHYSICS_REPLACE(82654130, physics::shift_points_fit)
PHYSICS_REPLACE(826542B0, physics::clearance_fit)
PHYSICS_REPLACE(82653FB0, physics::new_steering)
PHYSICS_REPLACE(82654BC8, physics::new_engine)
PHYSICS_REPLACE(826566F0, physics::new_gearbox)
PHYSICS_REPLACE(82654E38, physics::new_differentials)
PHYSICS_REPLACE(82654FB8, physics::new_drive)
PHYSICS_REPLACE(82655148, physics::new_bars)
PHYSICS_REPLACE(82656C60, physics::new_aero)
PHYSICS_REPLACE(82657BA0, physics::new_wheels)
PHYSICS_REPLACE(826584A8, physics::setup)
PHYSICS_REPLACE(82658358, physics::setup_again)
