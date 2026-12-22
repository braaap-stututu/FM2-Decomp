// Tyre temperature, pressure and wear, and the grip they leave (the game's 826635B8), per wheel and step.
#include "physics/forces.h"

namespace physics::tyre_heat
{
constexpr float kAmbient = 7e1f;           // F: the air and the road are always this
constexpr float kReferenceLoad = 4.1678267f; // 0.425 g: the load a tyre's slip is measured against, per car mass

static float Kelvin(float fahrenheit) { return MulAdd(fahrenheit, 0.5555555f, 255.37222f); }

// How far a slip is along this tyre's curve, whose width depends on the load
static float SlipWidth(TyreData tyre, float load)
{
    return Ramp(load, tyre.loadLow, tyre.slipScaleLow, tyre.loadHigh, tyre.slipScaleHigh);
}

PHYSICS_BRANCHES

void Update(Car car, Wheel wheel, float dt)
{
    const TyreData tyre = wheel.tyre;
    const Settings settings(car.base);
    const Contact ground = wheel.ground();
    float heating = 1.0f;
    IF (bool(ground))
        heating = car.surfaces[ground.surface].heating;
    const float simulated = car.tyreSimulation == Realism::Off ? 0.0f : 1.0f;

    // the angle between the tyre and the road, with what the slip angle adds
    const float lean = Dot(wheel.axle, wheel.groundNormal);
    float camber = lean;
    IF (wheel.slideSide > 0.0f)
        camber = -lean;
    float side = 1.0f;
    IF (wheel.side < 0.0f)
        side = -1.0f;
    const float gained = Ramp(-(wheel.slipSideMean * side), settings.FricCamberOffsetFric0, 0.0f, settings.FricCamberOffsetFric1, settings.FricCamberOffsetCamber1 * kDegrees);
    const float tilt = SubMul(SubMul(lean, gained, side), settings.CamberOffsetHackForTempCalcs * kDegrees, side);

    const float left = wheel.treadLeft, middle = wheel.treadMiddle, right = wheel.treadRight, core = wheel.core;
    const float temperature = MulAdd((right + middle) + left, 0.333333f, core);
    const float load = wheel.suspensionLoad + wheel.aeroLoad;
    const float slip = SlipWidth(tyre, load) / SlipWidth(tyre, car.mass * kReferenceLoad) * wheel.slipMean;
    const float speed = Length(PointVelocity(car, wheel.hub - car.position));

    // the tread loses heat to the air, faster at speed and faster again when hot
    const float airflow = MulAdd(speed, tyre.treadCoolingPerSpeed, 1.0f);
    const auto cooling = [&](float t)
    {
        float rate = (kAmbient - t) * airflow * tyre.treadCooling;
        IF (t > tyre.treadHot)
            rate = SubMul(rate, t - tyre.treadHot, tyre.treadHotCooling);
        return rate;
    };
    float leftRate = cooling(left), middleRate = cooling(middle), rightRate = cooling(right);

    // rolling and sliding put heat in
    float heat = 0.0f, coreRate = 0.0f;
    IF (bool(ground))
    {
        const float slide = Sqrt(MulAdd(wheel.slideSide, wheel.slideSide, wheel.slideForward * wheel.slideForward));
        const float bySlide = MulAdd(slide, tyre.heatPerSlide, 1.0f);
        const float byLoad = MulAdd(wheel.suspensionLoad + wheel.aeroLoad, tyre.heatPerLoad, 1.0f);
        const float rolling = std::fabs(wheel.spin) * wheel.radius * byLoad;
        float bySlip;
        IF (slip < tyre.treadSlip1)
            bySlip = Ramp(slip, tyre.treadSlip0, tyre.treadHeat0, tyre.treadSlip1, tyre.treadHeat1);
        else
            bySlip = Ramp(slip, tyre.treadSlip1, tyre.treadHeat1, tyre.treadSlip2, tyre.treadHeat2);
        heat = MulAdd(rolling, tyre.rollingHeat, byLoad * bySlide * bySlip * tyre.slidingHeat * heating);
        coreRate = Ramp(slip, tyre.coreSlip0, tyre.coreHeat0, tyre.coreSlip1, tyre.coreHeat1) * byLoad * bySlide * tyre.coreHeat * heating;
    }
    // a leaning tyre heats one edge more than the other
    const float shift = Ramp(tilt, -tyre.camberFull, -tyre.camberShift, tyre.camberFull, tyre.camberShift);
    leftRate = MulAdd(shift + 1.0f, heat, leftRate);
    middleRate = heat + middleRate;
    rightRate = MulAdd(1.0f - shift, heat, rightRate);

    // the core cools, faster when the tyre is hot, and gives some of its heat to the tread
    coreRate = SubMul(coreRate, core, tyre.coreCooling);
    IF (temperature > tyre.coreHot)
        coreRate = SubMul(coreRate, temperature - tyre.coreHot, tyre.coreHotCooling);
    const float outward = AtMost(core * tyre.coreToTread, tyre.coreToTreadMost);
    coreRate = coreRate - outward;
    leftRate = outward + leftRate;
    middleRate = outward + middleRate;
    rightRate = outward + rightRate;

    // the air inside: pressure follows the absolute temperature
    const float pressureNow = wheel.pressure;
    const float target = Kelvin(temperature) / Kelvin(wheel.coldTemperature);
    const float pressureRate = MulSub(target, wheel.coldPressure, pressureNow) * tyre.pressureRate;

    wheel.core = MulAdd(coreRate, dt, core);
    wheel.treadLeft = MulAdd(leftRate, dt, left);
    wheel.treadMiddle = MulAdd(middleRate, dt, middle);
    const float pressure = MulAdd(pressureRate, dt, pressureNow);
    wheel.pressure = pressure;
    wheel.treadRight = MulAdd(rightRate, dt, right);

    const float wearing = tyre.wearOfTemperature(temperature) * tyre.wearOfPressure(pressure) * heat * tyre.wearRate * simulated;
    wheel.wear = Clamp(MulAdd(wearing, dt, wheel.wear), 0.0f, simulated);

    // the grip left: each effect is a table's distance from 1, scaled, and counted as much as the surface grips
    float ofTemperature = 1.0f, ofPressure = 1.0f, ofWear = 1.0f;
    IF (car.isAI == 0)
    {
        ofTemperature = tyre.gripOfTemperature(temperature);
        ofPressure = tyre.gripOfPressure(wheel.pressure);
        ofWear = tyre.gripOfWear(wheel.wear);
    }
    const auto effect = [&](float scaled) { return MulAdd(scaled, heating, 1.0f) - 1.0f; };
    const float bySpeed = effect(tyre.gripOfSpeed(speed) - 1.0f);
    const float camberSide = effect((tyre.gripOfCamberSide(camber) - 1.0f) * settings.CamberAffectFrictionScale);
    const float camberForward = effect((tyre.gripOfCamberForward(camber) - 1.0f) * settings.CamberAffectFrictionScale);
    IF (car.plainGrip != 0)
    {
        wheel.gripSide = wheel.baseGrip;
        wheel.gripForward = wheel.baseGrip;
        return;
    }
    const float shared = effect((ofPressure - 1.0f) * settings.PressureAffectFrictionScale * simulated)
                       + effect((ofWear - 1.0f) * settings.WearAffectFrictionScale * simulated)
                       + effect((ofTemperature - 1.0f) * settings.TempAffectFrictionScale * simulated) + bySpeed;
    const float base = wheel.baseGrip;
    wheel.gripSide = ((camberSide + shared) + 1.0f) * base;
    wheel.gripForward = ((camberForward + shared) + 1.0f) * base;
}

PHYSICS_MODEL(826635B8, None, 0x0)
{
    const auto car = Arg<Car>(base, ctx.r3);
    Update(car, car.wheel(ctx.r4.u32), float(ctx.f1.f64));
}
} // namespace physics::tyre_heat

PHYSICS_REPLACE(826635B8, physics::tyre_heat)
