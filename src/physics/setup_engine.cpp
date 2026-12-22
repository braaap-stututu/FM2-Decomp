// Fitting the engine (the game's 826545F0): its torque curves with all its parts' factors, its boosts, and the speeds
// the clutch and the gauges go by.
//
// The parts' factors don't multiply, they add up: a +5% intake with a +5% camshaft makes +10%, not +10.25%. A boost's own
// factor counts against the engine as it then is, so 1.4 of boost on an engine with +20% of parts gives (1.2 + 0.4) / 1.2.
#include "physics/car_data.h"
#include "physics/forces.h"
#include "physics/performance.h"

#include <cfloat>

namespace physics
{
namespace engine_fit
{
PHYSICS_BRANCHES
constexpr float kHorsepower = 7.456999f; // 100 W
constexpr float kAtmosphere = 14.7f;     // psi
constexpr float kQuarterAtmosphere = 3.675f;

// A curve's highest value, and at which of the map's speeds it is
struct Peak
{
    float most = -FLT_MAX;
    uint32_t at = 0;
    explicit Peak(const EngineCurve& curve)
    {
        for (uint32_t i = 0; i < curve.count; i++)
            if (curve.value[i] > most)
                most = curve.value[i], at = i;
    }
};

static void Fit(Car car, CarData data)
{
    const StackFrame frame(car.base, 848);
    const Engine engine = car.engine;
    const CarData::Turbo turbo = data.turbo;
    const CarData::Charger charger = data.charger;

    // ---- what the parts add up to ----
    float turboRobs = 1.0f, chargerRobs = 1.0f;
    IF (turbo.fitted != 0)
        turboRobs = turbo.robs;
    IF (charger.fitted != 0)
        chargerRobs = charger.robs;
    const float parts = (data.ignition - 1.0f) + (data.block - 1.0f) + (data.camshaft - 1.0f) + (data.breathing - 1.0f)
        + (chargerRobs - 1.0f) + (turboRobs - 1.0f) + 1.0f;
    const float perParts = 1.0f / parts;
    float nitrousFactor = 1.0f, cooler = 1.0f;
    IF (data.nitrous != 0)
        nitrousFactor = ((data.nitrousFactor - 1.0f) + parts) / parts;
    IF (data.intercooler != 0)
        cooler = data.intercoolerFactor;
    float turboLow = 1.0f, turboHigh = 1.0f, chargerSlow = 1.0f, chargerFast = 1.0f;
    IF (turbo.fitted != 0)
    {
        turboLow = ((turbo.least - 1.0f) + parts) * perParts;
        turboHigh = ((turbo.most - 1.0f) + (cooler - 1.0f) + parts) * perParts; // an intercooler adds to full boost only
    }
    IF (charger.fitted != 0)
    {
        chargerSlow = ((charger.slow - 1.0f) + parts) * perParts;
        chargerFast = ((charger.fast - 1.0f) + (cooler - 1.0f) + parts) * perParts;
    }

    // ---- its speeds ----
    engine.inertia = MulAdd(data.inertiaScale * data.engineInertia, 0.01f, data.flywheelInertia * 0.01f);
    const float redline = data.redline * kRpm, last = data.mapLast * kRpm;
    engine.redline = redline;
    engine.mapCount = data.mapCount;
    engine.mapLast = last;
    engine.mapStep = last / float(data.mapCount - 1);
    engine.mapPerStep = 1.0f / engine.mapStep;
    car.idleSpeed = data.stallSpeed * kRpm;
    car.launchSpeedHigh = data.launchSpeed * kRpm;
    car.limiterSpeed = MulAdd(last - redline, 0.5f, redline); // halfway from the redline to where its curves end
    car.engineWearSpeed = data.wearSpeed;
    car.fuelIdle = data.fuelIdle;
    car.fuelFull = data.fuelFull;
    car.tank = data.tank;
    FitFragility(car.engineDamage, data.engineDamage, data.damage);

    // ---- its torque ----
    for (uint32_t throttle = 0; throttle < 2; throttle++)
    {
        const CarData::TorqueCurve curve = data.torque(throttle);
        for (uint32_t i = 0; i < engine.mapCount; i++)
        {
            float torque = curve.value[i] * curve.scale * 0.01f;
            IF (torque > 0.0f) // (its braking stays the same)
                torque = torque * parts;
            throttle == 0 ? engine.mapClosed[i] = torque : engine.mapOpen[i] = torque;
        }
    }
    const float drag = EngineTorque(engine, 0.0f, engine.redline);
    car.mostDrag = drag;
    car.perMostDrag = 1.0f / drag;
    car.mostDragPower = drag * engine.redline;
    car.perMostDragPower = 1.0f / car.mostDragPower;

    // ---- its boosts ----
    car.nitrousFitted = data.nitrous;
    car.nitrousFrom = data.nitrousFrom * kRpm;
    car.nitrousTo = data.nitrousTo * kRpm;
    car.nitrousFactor = nitrousFactor;
    car.nitrousRamp = Pick(0.001f - data.nitrousRamp, 0.001f, data.nitrousRamp);
    car.nitrousSupply = data.nitrousSupply;
    const auto boost = [&](float factor) { return MulAdd(factor - 1.0f, 2.0f, 1.0f) * kAtmosphere; }; // +50% takes twice the air
    car.turbo = turbo.fitted;
    car.turboInertia = turbo.inertia * 0.01f;
    car.turboFactorLow = turboLow;
    car.turboFactorHigh = turboHigh;
    car.turboSpinLow = turbo.leastPower * kHorsepower;
    car.turboSpinHigh = turbo.mostPower * kHorsepower;
    car.turboLow = kQuarterAtmosphere;
    car.turboHigh = boost(turbo.most);
    car.turboSpeedLow = turbo.dropSpeed[0] * kRpm;
    car.turboSpeedHigh = turbo.dropSpeed[1] * kRpm;
    car.turboShareLow = turbo.dropShare[0];
    car.turboShareHigh = turbo.dropShare[1];
    car.charger = charger.fitted;
    car.chargerKind = charger.kind;
    car.chargerLow = kQuarterAtmosphere;
    car.chargerFactorLow = chargerSlow;
    car.chargerFactorHigh = chargerFast;
    car.chargerSlow = boost(charger.slow);
    car.chargerHigh = boost(charger.fast);
    car.chargerSpeedLow = charger.dropSpeed[0] * kRpm;
    car.chargerSpeedHigh = charger.dropSpeed[1] * kRpm;
    car.chargerShareLow = charger.dropShare[0];
    car.chargerShareHigh = charger.dropShare[1];

    // ---- where it pulls best ----
    EngineCurve curve;
    TorqueCurve(car, curve);
    const Peak torque(curve);
    car.perMostTorque = 1.0f / torque.most;
    car.mostTorque = torque.most;
    car.mostTorqueSpeed = float(torque.at) * engine.mapStep;
    PowerCurve(car, curve);
    const Peak power(curve);
    car.perMostPower = 1.0f / power.most;
    car.mostPower = power.most;
    engine.torqueScale = 1.0f;
    car.launchSpeedHeld = float(power.at) * engine.mapStep;

    // ---- a launch's lowest engine speed: from 400 rpm on, the first at which it would no longer speed up by itself ----
    constexpr float k400Rpm = 41.887878f;
    car.launchSpeedLow = k400Rpm;
    for (uint32_t i = 0; i < engine.mapCount; i++)
    {
        const float speed = float(i) * engine.mapStep;
        IF (!(speed < k400Rpm) && !(engine.mapClosed[i] > 0.0f))
        {
            car.launchSpeedLow = speed;
            break;
        }
    }
    const float found = car.launchSpeedLow;
    const double low = found - k400Rpm >= 0.0f ? double(found) : 41.887879371643066; // (400 rpm again, as a double)
    car.launchSpeedLow = float(low);
    // it idles a step below that at the most, and at 350 rpm at the least
    const float idleMost = float(low - double(engine.mapStep));
    IF (car.idleSpeed > idleMost)
        car.idleSpeed = idleMost;
    car.idleSpeed = AtLeast(car.idleSpeed, 36.651894f);
    car.engineInFront = data.engineInFront;
}
PHYSICS_MODEL(826545F0, None, 0x0)
{
    Fit(Arg<Car>(base, ctx.r3), Arg<CarData>(base, ctx.r4));
}
} // namespace engine_fit
void FitEngine(Car car, CarData data) { engine_fit::Fit(car, data); }
} // namespace physics

PHYSICS_REPLACE(826545F0, physics::engine_fit)
