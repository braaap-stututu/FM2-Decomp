// What a car can do at a speed: brake (the game's 82660BC8), corner (826609F0) and accelerate (82661148), and its torque and
// power curves (82667610, 82660780). The game uses them to size the brakes, to limit the steering and to rate a car.
//
// All three work the same way. What a tyre can hold depends on its load, and the loads depend on what the tyres hold, as the
// weight shifts. So the game starts from the loads at rest and goes round six times, each time with the loads that follow from
// the last.
#include "physics/performance.h"
#include "physics/forces.h"
#include "physics/tyre_table.h"

#include "ppc_recomp_shared.h"

namespace physics
{
constexpr uint32_t kRounds = 6;
// a load can't be less than nothing nor more than all there is
static float LoadWithin(float load, float all) { return Clamp(load, Pick(-all, all, 0.0f), Pick(-all, 0.0f, all)); }

namespace peak_friction
{
PHYSICS_BRANCHES
// A tyre table's highest friction at a load, by its first two rows
static float At(TyreTable table, float load) { return Ramp(load, table.loadFirst, table.peak(0), table.loadLast, table.peak(1)); }
PHYSICS_MODEL(8266E4F8, Float, 0x0)
{
    ctx.f1.f64 = At(Arg<TyreTable>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace peak_friction
static float Friction(Wheel wheel, uint32_t table, float load)
{
    return peak_friction::At(TyreTable{ { wheel.base, wheel.tyre.at + table } }, load);
}

namespace axle_downforce
{
PHYSICS_BRANCHES
static void At(Car car, float speed, float& front, float& rear)
{
    const float v = Pick(speed, speed, 0.0f), square = v * v;
    // a wing's lever puts its force further out than its axle: more on that one and less on the other
    const float ofFront = car.frontWeight, ofRear = 1.0f - ofFront;
    const float frontOnFront = MulAdd(ofRear, car.frontAero.lever, ofFront);
    const float rearOnRear = MulAdd(1.0f - ofRear, car.rearAero.lever, ofRear);
    const float frontWing = car.frontAero.downforce * square, rearWing = car.rearAero.downforce * square;
    front = MulAdd(1.0f - rearOnRear, rearWing, MulAdd(car.bodyDownforceFront, square, frontOnFront * frontWing));
    rear = MulAdd(rearOnRear, rearWing, MulAdd(car.bodyDownforceRear, square, (1.0f - frontOnFront) * frontWing));
}
PHYSICS_MODEL(8265EC78, None, 0x0)
{
    float front, rear;
    At(Arg<Car>(base, ctx.r3), float(ctx.f1.f64), front, rear);
    lift::Store<float>(base, ctx.r4.u32, front);
    lift::Store<float>(base, ctx.r5.u32, rear);
}
} // namespace axle_downforce

namespace whole_drag
{
PHYSICS_BRANCHES
static float At(Car car, float speed)
{
    const Settings s(car.base);
    const float v = Pick(speed, speed, 0.0f), square = v * v;
    const float atSpeed = Ramp(std::fabs(v), s.HighSpeedDragSpeed0MetersSec, s.HighSpeedDragScale0, s.HighSpeedDragSpeed1MetersSec, s.HighSpeedDragScale1);
    float drag = atSpeed * car.bodyDrag * (car.bodyAeroScale * car.draftBodyDrag) * square;
    IF (car.frontWingGone == 0)
        drag = MulAdd(car.frontAero.drag * car.draftFrontDrag, square, drag);
    IF (car.rearWingGone == 0)
        drag = MulAdd(car.rearAero.drag * car.draftRearDrag, square, drag);
    return drag;
}
PHYSICS_MODEL(8265ECF8, Float, 0x0)
{
    ctx.f1.f64 = At(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace whole_drag

// The grip factors of the tyres' data that force_forward and force_side (forces.cpp) use too. (The game expects all four tyres to have
// the same, writes a warning to its log if not, and goes by the first)
namespace side_factor
{
PHYSICS_BRANCHES
static float Of(Car car) { return car.wheel(0).tyre.sideGrip; }
PHYSICS_MODEL(82660800, Float, 0x0) { ctx.f1.f64 = Of(Arg<Car>(base, ctx.r3)); }
} // namespace side_factor
namespace brake_factor
{
PHYSICS_BRANCHES
static float Of(Car car)
{
    float assist = Settings(car.base).ABSOffBrakingFrictionScale; // (a driver without ABS gets some help)
    IF (car.absFitted != 0)
        assist = 1.0f;
    return car.brakeGripScale * car.wheel(0).tyre.brakeGrip * assist;
}
PHYSICS_MODEL(82660888, Float, 0x0) { ctx.f1.f64 = Of(Arg<Car>(base, ctx.r3)); }
} // namespace brake_factor
namespace drive_factor
{
PHYSICS_BRANCHES
static float Of(Car car) { return car.driveGrip; }
PHYSICS_MODEL(82660940, Float, 0x0) { ctx.f1.f64 = Of(Arg<Car>(base, ctx.r3)); }
} // namespace drive_factor

// The loads on the axles, and how braking and accelerating shift them
struct AxleLoads
{
    float height;           // m, how high the centre of mass is
    float toFront, toRear;  // m, from it to each axle; toRear is below 0
    float weight, front, rear, all; // 100 N

    AxleLoads(Car car, float downFront, float downRear)
    {
        const Wheel f = car.wheel(0), r = car.wheel(2);
        height = ((r.radius - r.hubHeight) + (f.radius - f.hubHeight)) * 0.5f;
        toFront = f.placeForward, toRear = r.placeForward;
        weight = car.mass * kGravity;
        const float share = car.frontWeight;
        front = MulAdd(share, weight, downFront);
        rear = MulAdd(1.0f - share, weight, downRear);
        all = (weight + downFront) + downRear;
    }
    float between() const { return -toRear + toFront; }
};

namespace most_braking
{
PHYSICS_BRANCHES
static float At(Car car, float speed, float& frontForce, float& rearForce)
{
    const StackFrame frame(car.base, 256);
    float downFront, downRear;
    axle_downforce::At(car, speed, downFront, downRear);
    const float drag = whole_drag::At(car, speed);
    AxleLoads on(car, downFront, downRear);
    const float still = MulAdd(on.toFront, downRear, MulAdd(on.toFront, on.weight, -on.toRear * downRear));
    const Wheel front = car.wheel(0), rear = car.wheel(2);
    float frictionFront = 0, frictionRear = 0;
    for (uint32_t i = 0; i < kRounds; i++)
    {
        frictionFront = Friction(front, TyreData::kForwardTable, on.front * 0.5f) * front.baseGrip;
        frictionRear = Friction(rear, TyreData::kForwardTable, on.rear * 0.5f) * front.baseGrip; // (the front's, as the game has it)
        frontForce = frictionFront * on.front;
        rearForce = frictionRear * on.rear;
        const float leaves = SubMul(SubMul(still, frontForce, on.height), rearForce, on.height) / on.between();
        on.rear = LoadWithin(leaves, on.all);
        on.front = LoadWithin(on.all - on.rear, on.all);
    }
    const float holds = brake_factor::Of(car) * MulAdd(frictionRear, on.rear, frictionFront * on.front);
    return MulAdd(car.perMass, drag, holds * car.perMass);
}
PHYSICS_MODEL(82660BC8, Float, 0x0)
{
    const uint32_t frontOut = ctx.r5.u32, rearOut = ctx.r6.u32;
    float front, rear;
    ctx.f1.f64 = At(Car{ { base, ctx.r3.u32 - 0x4E0 } }, float(ctx.f1.f64), front, rear);
    if (frontOut != 0)
        lift::Store<float>(base, frontOut, front);
    if (rearOut != 0)
        lift::Store<float>(base, rearOut, rear);
}
} // namespace most_braking

namespace most_cornering
{
PHYSICS_BRANCHES
// Here the weight shifts to the outer wheels, each axle's by itself
struct Axle
{
    float load, half;       // 100 N, on both wheels, and half of it
    float inner, outer;     // on each
    float height, perTrack; // m, 1/m
    float innerFriction = 0, outerFriction = 0;

    Axle(float load, float height, float perTrack) : load(load), half(load * 0.5f), inner(half), outer(half), height(height), perTrack(perTrack) {}
    void lean(float force)
    {
        const float shift = force * height;
        inner = Pick(MulSub(perTrack, shift, half), 0.0f, SubMul(half, perTrack, shift));
        const float more = MulAdd(perTrack, shift, half);
        outer = Pick(load - more, more, load);
    }
};
static float At(Car car, float speed, float& frontOuter, float& rearOuter)
{
    const StackFrame frame(car.base, 272);
    float downFront, downRear;
    axle_downforce::At(car, speed, downFront, downRear);
    const auto height = [&](uint32_t i) { return car.wheel(i).radius - car.wheel(i).hubHeight; };
    const float share = car.frontWeight, mass = car.mass;
    Axle front(MulAdd(mass * share, kGravity, downFront), height(0), 1.0f / car.frontTrack);
    Axle rear(MulAdd((1.0f - share) * mass, kGravity, downRear), height(2), 1.0f / car.rearTrack);
    const auto friction = [&](uint32_t i, float load) { return Friction(car.wheel(i), TyreData::kSideTable, load) * car.wheel(i).baseGrip; };
    for (uint32_t i = 0; i < kRounds; i++)
    {
        front.innerFriction = friction(0, front.inner);
        front.outerFriction = friction(1, front.outer);
        rear.innerFriction = friction(3, rear.inner);
        rear.outerFriction = friction(2, rear.outer);
        const float frontForce = MulAdd(front.outerFriction, front.outer, front.innerFriction * front.inner);
        const float rearForce = MulAdd(rear.outerFriction, rear.outer, rear.innerFriction * rear.inner);
        front.lean(frontForce);
        rear.lean(rearForce);
    }
    frontOuter = front.outer;
    rearOuter = rear.outer;
    const float all = MulAdd(front.innerFriction, front.inner, MulAdd(front.outerFriction, front.outer,
        MulAdd(rear.outerFriction, rear.outer, rear.innerFriction * rear.inner)));
    return side_factor::Of(car) * (all * car.perMass);
}
PHYSICS_MODEL(826609F0, Float, 0x0)
{
    const uint32_t frontOut = ctx.r5.u32, rearOut = ctx.r6.u32;
    float front, rear;
    ctx.f1.f64 = At(Car{ { base, ctx.r3.u32 - 0x4E0 } }, float(ctx.f1.f64), front, rear);
    if (frontOut != 0)
        lift::Store<float>(base, frontOut, front);
    if (rearOut != 0)
        lift::Store<float>(base, rearOut, rear);
}
} // namespace most_cornering

namespace torque_curve
{
PHYSICS_BRANCHES
// (a turbo's boost at each speed is taken from the power at the speed before it)
static void Fill(Car car, uint32_t most, float* values, uint32_t& count, float& last)
{
    const Engine engine = car.engine;
    count = uint32_t(int32_t(int64_t(MulAdd(engine.mapPerStep, engine.redline, 0.5f)))) + 1;
    IF (!(count < most))
        count = most;
    IF (engine.mapCount < count)
        count = engine.mapCount;
    last = float(count) * engine.mapStep;
    float power = 0.0f;
    for (uint32_t i = 0; i < count; i++)
    {
        const float speed = float(i) * engine.mapStep;
        float turbo = 1.0f, charger = 1.0f, nitrous = 1.0f;
        IF (car.turbo != 0)
        {
            turbo = Ramp(power, car.turboSpinLow, car.turboFactorLow, car.turboSpinHigh, car.turboFactorHigh);
            IF (turbo > 1.0f)
                turbo = BoostAt(turbo, speed, car.turboSpeedLow, car.turboShareLow, car.turboSpeedHigh, car.turboShareHigh);
        }
        IF (car.charger != 0)
        {
            charger = Ramp(speed, 0.0f, car.chargerFactorLow, engine.redline, car.chargerFactorHigh);
            IF (charger > 1.0f)
                charger = BoostAt(charger, speed, car.chargerSpeedLow, car.chargerShareLow, car.chargerSpeedHigh, car.chargerShareHigh);
        }
        IF (car.nitrousFitted != 0)
        {
            const float within = Lower(speed - car.nitrousFrom, car.nitrousTo - speed); // it comes in over 400 rpm at either end
            nitrous = Ramp(within, 0.0f, 1.0f, 41.887878f, car.nitrousFactor);
        }
        const float torque = ((((nitrous - 1.0f) + (charger - 1.0f)) + (turbo - 1.0f)) + 1.0f) * engine.mapOpen[i];
        values[i] = torque;
        power = torque * speed;
    }
}
// for the game's own callers: the values into r4, no more than r5; their number into r6 and the last speed into r7
static void Hand(PPCContext& ctx, uint8_t* base, bool power)
{
    const uint32_t to = ctx.r4.u32, most = ctx.r5.u32, countOut = ctx.r6.u32, lastOut = ctx.r7.u32;
    const Car car{ { base, ctx.r3.u32 - 0x4E0 } };
    EngineCurve curve;
    Fill(car, std::min(most, EngineCurve::kMost), curve.value, curve.count, curve.last);
    lift::Store<uint32_t>(base, countOut, curve.count);
    lift::Store<float>(base, lastOut, curve.last);
    for (uint32_t i = 0; i < curve.count; i++)
        lift::Store<float>(base, to + i * 4, power ? float(i) * car.engine.mapStep * curve.value[i] : curve.value[i]);
}
PHYSICS_MODEL(82667610, None, 0x0)
{
    Hand(ctx, base, false);
}
} // namespace torque_curve
namespace power_curve
{
PHYSICS_BRANCHES
PHYSICS_MODEL(82660780, None, 0x0)
{
    torque_curve::Hand(ctx, base, true);
}
} // namespace power_curve
void TorqueCurve(Car car, EngineCurve& curve) { torque_curve::Fill(car, EngineCurve::kMost, curve.value, curve.count, curve.last); }
void PowerCurve(Car car, EngineCurve& curve) // (82660780)
{
    TorqueCurve(car, curve);
    for (uint32_t i = 0; i < curve.count; i++)
        curve.value[i] = float(i) * car.engine.mapStep * curve.value[i];
}

namespace curve_value
{
PHYSICS_BRANCHES
// A value from a curve, linear between its points; past an end, that end's
template <typename F> static float At(F value, uint32_t count, float first, float last, float x)
{
    const float perStep = float(count - 1) / (last - first), step = 1.0f / perStep;
    const float along = Clamp(x, Lower(first, last), Higher(first, last)) - first;
    const uint32_t cell = std::min(uint32_t(int64_t(along * perStep)), count - 2);
    const float part = SubMul(along, float(int32_t(cell)), step) * perStep;
    return MulAdd(part, value(cell + 1) - value(cell), value(cell));
}
PHYSICS_MODEL(825745C8, Float, 0x0)
{
    const uint32_t values = ctx.r3.u32;
    ctx.f1.f64 = At([&](uint32_t i) { return lift::Load<float>(base, values + i * 4); }, ctx.r4.u32, float(ctx.f1.f64), float(ctx.f2.f64), float(ctx.f3.f64));
}
} // namespace curve_value

namespace most_acceleration
{
PHYSICS_BRANCHES
// In the lowest gear that isn't past the redline at this speed; while the clutch still slips (light: the launch), with the engine at its most power
static float At(Car car, float speed)
{
    const StackFrame frame(car.base, 896);
    EngineCurve curve;
    TorqueCurve(car, curve);
    const auto torqueAt = [&](float engineSpeed) { return curve_value::At([&](uint32_t i) { return curve.value[i]; }, curve.count, 0.0f, curve.last, engineSpeed); };
    const float radius = car.driveWheel(0).radius, axle = car.axleRatio;
    float ratio, torque;
    IF (car.shifting == 0)
    {
        uint32_t gear = 1;
        const float redline = car.engine.redline;
        while (gear < car.gears && !(speed < redline * radius / (axle * car.gearRatio(gear))))
            gear++;
        IF (gear >= car.gears)
            return 0.0f;
        torque = torqueAt(car.gearRatio(gear) * axle * speed / radius);
        ratio = car.gearRatio(gear) * axle;
    }
    else
    {
        const float engineSpeed = car.launchSpeedHeld;
        torque = torqueAt(engineSpeed);
        ratio = radius * engineSpeed / (axle * speed) * axle;
    }
    const float pulls = car.gearEfficiency * (ratio * torque); // 100 Nm at the wheels

    float downFront, downRear;
    axle_downforce::At(car, speed, downFront, downRear);
    const float drag = whole_drag::At(car, speed);
    AxleLoads on(car, downFront, downRear);
    const Wheel front = car.wheel(0), rear = car.wheel(2);
    const float factor = drive_factor::Of(car);
    const uint32_t driven = car.driven;
    float frontForce = 0, rearForce = 0;
    for (uint32_t i = 0; i < kRounds; i++)
    {
        const float frictionFront = Friction(front, TyreData::kForwardTable, on.front * 0.5f) * front.baseGrip;
        const float frictionRear = Friction(rear, TyreData::kForwardTable, on.rear * 0.5f) * front.baseGrip;
        frontForce = factor * frictionFront * on.front;
        rearForce = factor * frictionRear * on.rear;
        // the share of what the driven tyres can hold that the engine has to give
        const auto share = [&](float torque)
        {
            const float most = Pick(1e-5f - torque, 1e-5f, torque);
            return Pick(pulls - most, most, pulls) / most;
        };
        IF (driven == Drive::FrontWheels)
        {
            const float used = share(front.radius * frontForce);
            rearForce = 0.0f;
            frontForce = used * frontForce;
        }
        else IF (driven == Drive::RearWheels)
        {
            const float used = share(rear.radius * rearForce);
            frontForce = 0.0f;
            rearForce = used * rearForce;
        }
        else IF (driven == Drive::AllWheels)
        {
            const float used = share(MulAdd(rear.radius, rearForce, front.radius * frontForce));
            rearForce = used * rearForce;
            frontForce = used * frontForce;
        }
        const float leaves = (frontForce * on.height / factor + on.toFront * downRear + -on.toRear * downRear + on.toFront * on.weight
            + rearForce * on.height / factor) / on.between();
        on.rear = LoadWithin(leaves, on.all);
        on.front = LoadWithin(on.all - on.rear, on.all);
    }
    return ((rearForce + frontForce) - drag) * car.perMass;
}
PHYSICS_MODEL(82661148, Float, 0x0)
{
    ctx.f1.f64 = At(Car{ { base, ctx.r3.u32 - 0x4E0 } }, float(ctx.f1.f64));
}
} // namespace most_acceleration

// What the game rates a car's acceleration by: its mean over 13 speeds, from 20 to 80 mph
namespace acceleration_rating
{
PHYSICS_BRANCHES
static float Of(Car car)
{
    constexpr uint32_t kSpeeds = 13;
    float sum = 0.0f;
    for (uint32_t i = 0; i < kSpeeds; i++)
        sum = most_acceleration::At(car, Ramp(float(i), 0.0f, 8.9407997f, 12.0f, 35.763199f)) + sum;
    return sum * 0.07692308f;
}
PHYSICS_MODEL(82661050, Float, 0x0)
{
    const StackFrame frame(base, 176);
    ctx.f1.f64 = Of(Car{ { base, ctx.r3.u32 - 0x4E0 } });
}
} // namespace acceleration_rating

float MostBraking(Car car, float speed, float* front, float* rear)
{
    float a, b;
    const float most = most_braking::At(car, speed, a, b);
    if (front)
        *front = a;
    if (rear)
        *rear = b;
    return most;
}
float MostCornering(Car car, float speed, float* front, float* rear)
{
    float a, b;
    const float most = most_cornering::At(car, speed, a, b);
    if (front)
        *front = a;
    if (rear)
        *rear = b;
    return most;
}
float MostAcceleration(Car car, float speed) { return most_acceleration::At(car, speed); }
} // namespace physics

PHYSICS_REPLACE(8266E4F8, physics::peak_friction)
PHYSICS_REPLACE(8265EC78, physics::axle_downforce)
PHYSICS_REPLACE(8265ECF8, physics::whole_drag)
PHYSICS_REPLACE(82660800, physics::side_factor)
PHYSICS_REPLACE(82660888, physics::brake_factor)
PHYSICS_REPLACE(82660940, physics::drive_factor)
PHYSICS_REPLACE(82660BC8, physics::most_braking)
PHYSICS_REPLACE(826609F0, physics::most_cornering)
PHYSICS_REPLACE(82667610, physics::torque_curve)
PHYSICS_REPLACE(82660780, physics::power_curve)
PHYSICS_REPLACE(825745C8, physics::curve_value)
PHYSICS_REPLACE(82661148, physics::most_acceleration)
PHYSICS_REPLACE(82661050, physics::acceleration_rating)
