// Fitting the wheels and the suspension (the game's 82656CF8): where each wheel is, its arm, its springs and dampers, its
// angles, and how high the car stands.
#include "physics/car_data.h"
#include "physics/forces.h"
#include "physics/rotation.h"
#include "physics/solve.h"

#include "ppc_recomp_shared.h"

namespace physics
{
namespace tyre_width
{
PHYSICS_BRANCHES
PHYSICS_MODEL(8266E300, Float, 0x0)
{
    ctx.f1.f64 = Arg<TyreSource>(base, ctx.r3).widthMetres();
}
} // namespace tyre_width

namespace tyre_radius
{
PHYSICS_BRANCHES
PHYSICS_MODEL(8266EA70, Float, 0x0)
{
    ctx.f1.f64 = Arg<TyreSource>(base, ctx.r3).radius();
}
} // namespace tyre_radius

namespace travel
{
PHYSICS_BRANCHES
// How far the spring lets the wheel down: three quarters of the way the weight has pressed it in, and at least 7 cm
static void Fit(Wheel wheel)
{
    const float rest = wheel.springRest, pressed = wheel.hubHeight - rest;
    IF (pressed > 0.07f)
    {
        const float down = pressed * 0.75f;
        wheel.travelTop = wheel.hubHeight - Pick(0.07f - down, 0.07f, down);
    }
    else
        wheel.travelTop = rest;
}
PHYSICS_MODEL(826551C0, None, 0x0)
{
    Fit(Arg<Wheel>(base, ctx.r3));
}
} // namespace travel

namespace wheels_fit
{
PHYSICS_BRANCHES
// What the two wheels of an axle share. Heights are from the car's centre of mass
struct Axle
{
    SpringSource springs{};
    AxleTuning tuning{};
    TyreSource tyre{};
    TyreData fitted{};
    float track = 0;      // m, over the outsides of the tyres
    float grip = 0;
    float forward = 0;    // the axle's place, in shares of the wheelbase from its middle
    float radius = 0;
    float rideHeight = 0; // as tuned
    float hubAtMost = 0;  // the wheel's centre with the car as high as it can be set, and as it is set
    float hub = 0;
    float armLength = 0;
    float camber = 0;     // rad, from setting the car lower or higher than its arms are level
};

// An axle on arms: how long they are, and what the ride height does to the camber. An arm that would point too steeply down
// with the wheel all the way up gets its inner end moved out first, once
static void FitArm(CarData data, Axle& axle)
{
    const SpringSource springs = axle.springs;
    float across = 0.0f;
    for (uint32_t i = 0; i < 2; i++)
    {
        const float height = springs.pivotHeight;
        across = MulSub(axle.track, 0.5f, springs.pivotInTyre) - springs.pivotSide;
        axle.armLength = Sqrt(MulAdd(height, height, across * across));
        const float up = std::fabs(axle.radius - (data.centreHeight + springs.heightSquashed) - (height + axle.hubAtMost));
        const float down = std::fabs(-height - 0.07f);
        const float steepest = Pick(up - down, up, down);
        const float limit = Atan(lift::Load<float>(data.base, 0x829B64D0)); // (20 degrees, as a slope)
        IF (!(steepest / across > limit))
            break;
        IF (i == 0)
            springs.pivotSide = springs.pivotSide - (steepest / (limit - 0.001f) - across);
    }
    const float down = springs.pivotHeight - (axle.hub - axle.hubAtMost);
    float ratio = springs.camberDown;
    IF (down < 0.0f)
        ratio = springs.camberUp;
    axle.camber = -(down * (1.0f / across) * ratio); // (past 0.6 the game writes a warning to its log)
}

static void FitAxle(CarData data, Axle& axle)
{
    const SpringSource springs = axle.springs;
    const float centre = data.centreHeight;
    axle.radius = axle.tyre.radius();
    axle.hubAtMost = axle.radius - (springs.heightMost + centre);
    axle.rideHeight = Between(springs.heightLeast, springs.heightMost, axle.tuning.slider[AxleTuning::RideHeight]);
    axle.hub = axle.radius - (axle.rideHeight + centre);
}

static void FitWheel(Car car, CarData data, const Axle& axle, uint32_t i, Vector pinAxis)
{
    const Settings s(car.base);
    const Wheel wheel = car.wheel(i);
    const SpringSource springs = axle.springs;
    const auto slider = [&](uint32_t which) { return axle.tuning.slider[which]; };
    const bool front = i < 2;
    const float way = i == 1 || i == 2 ? 1.0f : -1.0f; // to the right, or the left
    const float mass = car.mass, tyreWidth = axle.tyre.widthMetres();
    // an uneven weight puts the centre of mass, from which all this is measured, to a side. By the front's track, for both
    const float sideways = (data.frontTrack + data.frontSpacers) * (data.leftWeight - 0.5f);
    const float forward = (data.frontWeight - 0.5f) * data.wheelbase;

    wheel.index = int32_t(i);
    wheel.armed = springs.armed;
    wheel.steers = front;
    wheel.rear = !front;
    wheel.gripAll = 1.0f;
    wheel.radius = axle.radius;
    wheel.perRadius = 1.0f / axle.radius;
    wheel.castRadius = tyreWidth * 0.5f;
    wheel.side = (way > 0.0f ? MulSub(axle.track, 0.5f, tyreWidth * 0.5f) : MulAdd(tyreWidth, 0.5f, axle.track * -0.5f)) - sideways;
    wheel.placeForward = MulSub(data.wheelbase, axle.forward, forward);
    wheel.hubHeight = axle.hub;
    wheel.rideHeight = axle.rideHeight;
    wheel.brakeStrength = 0.0f; // (setup.cpp works them out)
    wheel.handbrakeStrength = 0.0f;
    wheel.baseGrip = axle.grip;

    wheel.travelBottom = axle.radius - (data.centreHeight + springs.heightSquashed);
    wheel.springSpeed = springs.springSpeedMost;
    wheel.inertia = springs.axleInertia * 0.01f;
    // the database has these per 100 kg, so that one row suits a car whatever its weight
    wheel.springRate = Between(springs.rateLeast, springs.rateMost, slider(AxleTuning::SpringRate)) * mass;
    wheel.bumpDamping = Between(springs.bumpLeast, springs.bumpMost, slider(AxleTuning::Bump)) * mass;
    wheel.bumpForceMost = springs.bumpForceMost * mass;
    wheel.reboundDamping = Between(springs.reboundLeast, springs.reboundMost, slider(AxleTuning::Rebound)) * mass;
    wheel.reboundForceMost = springs.reboundForceMost * mass;
    wheel.bumpDampingLeaned = mass * 8.0f;
    wheel.bumpStopRate = springs.bumpStopRate * mass;
    wheel.bumpStopDamping = springs.bumpStopDamping * mass;

    wheel.armSide = (way > 0.0f ? springs.pivotSide : -springs.pivotSide) - sideways;
    wheel.armHeight = springs.pivotHeight + axle.hubAtMost;
    wheel.armOffset = way > 0.0f ? MulSub(tyreWidth, 0.5f, springs.pivotInTyre) : SubMul(springs.pivotInTyre, tyreWidth, 0.5f);
    wheel.armLength = axle.armLength;
    wheel.camberUp = springs.camberUp;
    wheel.camberDown = springs.camberDown;
    const float toe = Between(s.TuneToeMin, s.TuneToeMax, slider(AxleTuning::Toe)) * kDegrees;
    wheel.toe = way > 0.0f ? toe : -toe;
    const float camber = Between(s.TuneCamberMin, s.TuneCamberMax, slider(AxleTuning::Camber));
    wheel.camber = way > 0.0f ? -(camber * kDegrees) - axle.camber : MulAdd(camber, kDegrees, axle.camber);
    wheel.pinAxis = pinAxis;
    const float pin = front ? float(springs.pinOffset) : 0.0f;
    wheel.pinPoint = Point(front && way > 0.0f ? -pin : pin, 0.0f, 0.0f);
    lift::Store<uint32_t>(car.base, wheel.at + 0x3B0, axle.fitted.at);
}

// The springs' lengths without a load, so that the car stands level at the height it is set to: the four carry its weight, and
// front and rear don't tip it. (Two equations, for the front's length and the rear's)
static void FitSprings(Car car)
{
    const Wheel front = car.wheel(0), rear = car.wheel(3);
    const float frontRate = front.springRate, rearRate = rear.springRate;
    const float frontHeight = front.hubHeight, rearHeight = rear.hubHeight;
    const double frontTip = front.placeForward * frontRate, rearTip = -rear.placeForward * rearRate;
    const double weight = car.mass * 4.903325f; // half of it: a side's
    const double tip = double(rearHeight) * rearTip - double(frontHeight) * frontTip;
    const double carry = (weight - double(rearRate * rearHeight)) - double(frontRate * frontHeight);
    const double by = double(frontRate) * rearTip + double(rearRate) * frontTip;
    const float frontRest = float(-(carry * rearTip - -(tip * double(rearRate))) / by);
    const float rearRest = float((tip * double(frontRate) - carry * frontTip) / by);
    car.wheel(0).springRest = car.wheel(1).springRest = frontRest;
    car.wheel(3).springRest = car.wheel(2).springRest = rearRest;
}

static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 448);
    const Settings s(car.base);
    Axle front{ data.frontSprings, data.tuning.front, data.frontTyre, TyreData{ { car.base, car.at + 0x20D0 } } };
    Axle rear{ data.rearSprings, data.tuning.rear, data.rearTyre, TyreData{ { car.base, car.at + 0x2CC8 } } };
    front.track = data.frontTrack + data.frontSpacers;
    rear.track = data.rearTrack + data.rearSpacers;
    front.grip = data.frontGrip;
    rear.grip = data.rearGrip;
    front.forward = 0.5f;
    rear.forward = -0.5f;
    FitAxle(data, front);
    FitAxle(data, rear);
    IF (front.springs.armed == 1)
        FitArm(data, front);
    else
        front.armLength = front.track * 0.5f;
    IF (rear.springs.armed == 1)
        FitArm(data, rear);
    else
        rear.armLength = rear.track * 0.5f;

    // the line a front wheel steers about leans back by the caster
    const float caster = Between(s.TuneCasterMin, s.TuneCasterMax, front.tuning.slider[AxleTuning::Caster]) * kDegrees;
    const float cos = CallGame(sub_8242DAC8, car.base, 0, caster), sin = CallGame(sub_8242D9F8, car.base, 0, caster);
    const Vector pinAxis = Point(0.0f, cos, -sin, lift::Load<float>(car.base, frame.at + 124)); // (its fourth lane is stack)
    const Vector none = Point(0.0f, 0.0f, 0.0f);
    FitWheel(car, data, front, 0, pinAxis);
    FitWheel(car, data, front, 1, pinAxis);
    FitWheel(car, data, rear, 2, none);
    FitWheel(car, data, rear, 3, none);
    FitSprings(car);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        travel::Fit(wheel);
        const float slider = (i < 2 ? front : rear).tuning.slider[AxleTuning::Pressure];
        wheel.coldPressure = Between(s.TuneTirePressureMin, s.TuneTirePressureMax, slider);
    }
    FitTyre(front.fitted, front.tyre, car.wheel(0).coldPressure);
    FitTyre(rear.fitted, rear.tyre, car.wheel(3).coldPressure);
}
PHYSICS_MODEL(82656CF8, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace wheels_fit
void FitWheels(Car car, CarData data) { wheels_fit::Fit(car, data); }
} // namespace physics

PHYSICS_REPLACE(8266E300, physics::tyre_width)
PHYSICS_REPLACE(8266EA70, physics::tyre_radius)
PHYSICS_REPLACE(826551C0, physics::travel)
PHYSICS_REPLACE(82656CF8, physics::wheels_fit)
