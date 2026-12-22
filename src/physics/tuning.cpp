// The tuning sliders (the game's 82658028, 82657E60, 82657C90). The menu and the garage keep each as a share of its
// range, 0 to 1, or as something below 0: untuned. Before a car is set up, every untuned one gets the share at which the
// car's own standard value lies. setup*.cpp turns the shares into values.
#include "physics/car_data.h"

#include "ppc_recomp_shared.h"

namespace physics
{
namespace slider
{
PHYSICS_BRANCHES
// (the game also writes a warning to its log if the standard value is outside the range)
static float Share(float wanted, float standard, float least, float most)
{
    float share = wanted;
    IF (wanted < 0.0f)
    {
        IF (least == most)
            share = 0.5f;
        else
            share = Ramp(standard, least, 0.0f, most, 1.0f);
    }
    return Clamp(share, 0.0f, 1.0f);
}
PHYSICS_MODEL(82657C90, Float, 0x0)
{
    ctx.f1.f64 = Share(float(ctx.f1.f64), float(ctx.f2.f64), float(ctx.f3.f64), float(ctx.f4.f64));
}
} // namespace slider
using slider::Share;

namespace axle_tuning
{
PHYSICS_BRANCHES
// (the game builds the axle's whole tyre here too, and doesn't use it)
static void Fill(CarData data, AxleTuning to, AxleTuning wanted, bool front)
{
    using T = AxleTuning;
    const StackFrame frame(data.base, 3200);
    SpringSource springs{};
    CarData::Lock lock{};
    IF (front)
        springs = data.frontSprings, lock = data.frontLock;
    else
        springs = data.rearSprings, lock = data.rearLock;
    const Settings s(data.base);
    const auto fill = [&](uint32_t which, float standard, float least, float most)
    {
        to.slider[which] = Share(wanted.slider[which], standard, least, most);
    };
    fill(T::Pressure, 30.0f, s.TuneTirePressureMin, s.TuneTirePressureMax); // psi, whatever the car
    fill(T::Camber, springs.camber, s.TuneCamberMin, s.TuneCamberMax);
    fill(T::Toe, springs.toe, s.TuneToeMin, s.TuneToeMax);
    fill(T::Caster, springs.caster, s.TuneCasterMin, s.TuneCasterMax);
    // these four have ranges of the car's own
    fill(T::SpringRate, springs.rateStandard, springs.rateLeast, springs.rateMost);
    fill(T::AntiRoll, springs.barStandard, springs.barLeast, springs.barMost);
    fill(T::RideHeight, springs.heightStandard, springs.heightLeast, springs.heightMost);
    fill(T::Bump, springs.bumpStandard, springs.bumpLeast, springs.bumpMost);
    fill(T::Rebound, springs.reboundStandard, springs.reboundLeast, springs.reboundMost);
    fill(T::LockLoaded, lock.loaded, s.TuneLSDTorqueMin, s.TuneLSDTorqueMax);
    fill(T::LockIdle, lock.idle, s.TuneLSDTorqueMin, s.TuneLSDTorqueMaxDecel);
}
PHYSICS_MODEL(82657E60, None, 0x0)
{
    Fill(Arg<CarData>(base, ctx.r3), Arg<AxleTuning>(base, ctx.r4), Arg<AxleTuning>(base, ctx.r5), ctx.r7.s32 != 0);
}
} // namespace axle_tuning

namespace tuning
{
PHYSICS_BRANCHES
static void Fill(CarData data, Tuning wanted)
{
    const StackFrame frame(data.base, 176);
    const Settings s(data.base);
    const Tuning to = data.tuning;
    to.fuel = Share(wanted.fuel, 1.0f, 0.0f, 1.0f); // a full tank
    to.frontDownforce = Share(wanted.frontDownforce, data.frontAero.standard, 0.0f, 1.0f);
    to.rearDownforce = Share(wanted.rearDownforce, data.rearAero.standard, 0.0f, 1.0f);
    to.finalDrive = Share(wanted.finalDrive, data.finalDrive, s.TuneFinalDriveRatioMin, s.TuneFinalDriveRatioMax);
    to.gear[0] = 0.5f; // reverse can't be tuned
    for (uint32_t gear = 1; gear < data.gears; gear++)
        to.gear[gear] = Share(wanted.gear[gear], data.gear[gear], s.TuneGearRatioMin, s.TuneGearRatioMax);
    to.handbrake = Share(wanted.handbrake, data.handbrake, s.TuneHandbrakePressureMin, s.TuneHandbrakePressureMax);
    to.brakePressure = Share(wanted.brakePressure, data.brakePressure, 0.0f, 1.0f);
    to.brakeBias = Share(wanted.brakeBias, data.brakeBias, 0.0f, 1.0f);
    const float split = Share(wanted.torqueSplit, data.torqueSplit, s.TuneDiffTorqueSplitMax, s.TuneDiffTorqueSplitMin);
    to.torqueSplit = Clamp(split, 0.0f, 1.0f);
    to.stability = Share(wanted.stability, 1.0f, s.TuneSTMScaleMin, s.TuneSTMScaleMax);
    to.tractionTakeoff = Share(wanted.tractionTakeoff, data.tractionTakeoff, s.TuneTCSSlipDefMin, s.TuneTCSSlipDefMax);
    to.tractionMoving = Share(wanted.tractionMoving, data.tractionMoving, s.TuneTCSSlipDefMin, s.TuneTCSSlipDefMax);
    to.steerSpeed = Share(wanted.steerSpeed, 0.5f, 0.0f, 1.0f);
    to.steerAmount = Share(wanted.steerAmount, 0.5f, 0.0f, 1.0f);
    axle_tuning::Fill(data, to.front, wanted.front, true);
    axle_tuning::Fill(data, to.rear, wanted.rear, false);
}
PHYSICS_MODEL(82658028, None, 0x0)
{
    Fill(Arg<CarData>(base, ctx.r3), Arg<Tuning>(base, ctx.r4));
}
} // namespace tuning
void FillTuning(CarData data, Tuning wanted) { tuning::Fill(data, wanted); }
} // namespace physics

PHYSICS_REPLACE(82657C90, physics::slider)
PHYSICS_REPLACE(82657E60, physics::axle_tuning)
PHYSICS_REPLACE(82658028, physics::tuning)
