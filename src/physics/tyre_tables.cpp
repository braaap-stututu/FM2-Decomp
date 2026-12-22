// A tyre from the database made ready for the physics (the game's 8266E598): its two force tables (force against slip, a
// curve per load: 8266E318), the curves of what heat, pressure, camber and the like do to its grip, and the rest in the
// physics' units.
#include "physics/car_data.h"
#include "physics/tyre_table.h"

namespace physics
{
// A table as the database has it: a row of 0x198 bytes per load
struct TyreCurveSource : Object
{
    FIELD(uint32_t, loads, 0x0);
    FIELD(float, slipLast, 0x4);
    FIELD(float, loadFirst, 0x8); // kgf
    FIELD(float, loadLast, 0xC);
    FIELD(float, loadRated, 0x10);
    FIELD(uint32_t, slips, 0x14);
    float rowScale(uint32_t load) const { return lift::Load<float>(base, at + 0x18 + load * 0x198); } // the friction at this load
    float shape(uint32_t load, uint32_t slip) const { return lift::Load<float>(base, at + 0x1C + load * 0x198 + slip * 4); }
};

namespace tyre_table
{
PHYSICS_BRANCHES
static void Build(TyreTable table, TyreCurveSource source, float grip, float slipScale)
{
    table.loadFirst = source.loadFirst * kKgf;
    table.loadLast = source.loadLast * kKgf;
    table.loads = source.loads;
    table.loadStep = (table.loadLast - table.loadFirst) / float(source.loads - 1);
    table.perLoadStep = 1.0f / table.loadStep;
    table.slipFirst = 0.0f;
    table.slipLast = source.slipLast * slipScale;
    table.slips = source.slips;
    table.slipStep = table.slipLast / float(source.slips - 1);
    table.perSlipStep = 1.0f / table.slipStep;
    for (uint32_t load = 0; load < table.loads; load++)
    {
        float peak = 0.0f;
        uint32_t peakSlip = 0;
        for (uint32_t slip = 0; slip < table.slips; slip++)
        {
            const float force = source.rowScale(load) * source.shape(load, slip) * grip;
            table.setForce(load, slip, force);
            IF (force > peak)
            {
                peak = force;
                peakSlip = slip;
            }
        }
        table.setPeak(load, MulAdd(float(peakSlip), table.slipStep, table.slipFirst), peak);
    }

    // Friction falls with load, about linearly: friction = a - b * load through the first two rows. The force
    // friction * load is then largest at a / 2b, and more load than that would only lose grip.
    const float lo = table.loadFirst, hi = table.loadLast;
    const float first = source.rowScale(0), second = source.rowScale(1);
    IF (hi > lo && second < first)
    {
        const float span = hi - lo;
        const float across = MulSub(first, lo, second * lo) / span;
        table.loadOfMostForce = (-first - across) * (span / ((second - first) * 2.0f));
        table.loadLimit = AtMost(source.loadRated * kKgf, table.loadOfMostForce);
    }
    else
    {
        table.loadOfMostForce = 0.0f;
        table.loadLimit = source.loadRated * kKgf;
    }
}
PHYSICS_MODEL(8266E318, None, 0x4000)
{
    Build(Arg<TyreTable>(base, ctx.r3), Arg<TyreCurveSource>(base, ctx.r4), float(ctx.f1.f64), float(ctx.f2.f64));
}
} // namespace tyre_table

namespace curve
{
PHYSICS_BRANCHES
PHYSICS_MODEL(82675708, Float, 0x0)
{
    ctx.f1.f64 = Arg<Curve>(base, ctx.r3)(float(ctx.f1.f64));
}
} // namespace curve

namespace curve_copy
{
PHYSICS_BRANCHES
static void Copy(Curve to, CurveSource from)
{
    to.count = from.count;
    to.first = from.first;
    to.last = from.last;
    to.perStep = float(from.count - 1) / (to.last - to.first);
    to.step = 1.0f / to.perStep;
    for (uint32_t i = 0; i < from.count; i++)
        to.value[i] = from.value[i] * from.scale;
}
PHYSICS_MODEL(82675618, None, 0x0)
{
    Copy(Arg<Curve>(base, ctx.r3), Arg<CurveSource>(base, ctx.r4));
}
} // namespace curve_copy

namespace curve_units
{
PHYSICS_BRANCHES
// What the curve is against, in other units
static void Convert(Curve curve, float unit)
{
    const float first = unit * curve.first, last = unit * curve.last;
    curve.first = first;
    curve.last = last;
    curve.perStep = float(curve.count - 1) / (last - first);
    curve.step = 1.0f / curve.perStep;
}
PHYSICS_MODEL(826756B0, None, 0x0)
{
    Convert(Arg<Curve>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace curve_units

namespace tyre_fit
{
PHYSICS_BRANCHES
// pressure: psi, the tuning's. It moves the slip at which the tyre peaks; none (below 0) leaves that alone
static void Fit(TyreData tyre, TyreSource source, float pressure)
{
    const StackFrame frame(tyre.base, 256);
    const auto word = [&](uint32_t to, uint32_t from) { lift::Store<float>(tyre.base, tyre.at + to, lift::Load<float>(tyre.base, source.at + from)); };
    word(0x0, 0x0), word(0x4, 0x4), word(0x8, 0x8); // the size
    for (uint32_t i = 0; i < 6; i++)
        word(0xC + i * 4, 0x18 + i * 4); // sideGrip to driveSpeedFast

    // (a width outside the two gets a warning in the game's log)
    const float ofWidth = Ramp(source.width, source.widths[0], source.gripOfWidth[0], source.widths[1], source.gripOfWidth[1]);
    float ofPressure = 1.0f;
    IF (pressure > 0.0f)
    {
        const Curve slips{ { frame.base, frame.at + 80 } };
        curve_copy::Copy(slips, source.curve(TyreSource::kSlipOfPressure));
        ofPressure = slips(pressure);
    }
    const float grip = source.grip * ofWidth, slipScale = source.slipScale * ofPressure;
    const auto table = [&](uint32_t to, uint32_t from)
    {
        tyre_table::Build(TyreTable{ { tyre.base, tyre.at + to } }, TyreCurveSource{ { tyre.base, source.at + from } }, grip, slipScale);
    };
    table(TyreData::kForwardTable, TyreSource::kForwardTable);
    const float degrees = source.sideTableSlip; // (to radians for as long as the table is built)
    source.sideTableSlip = degrees * kDegrees;
    table(TyreData::kSideTable, TyreSource::kSideTable);
    source.sideTableSlip = degrees;

    word(0x6E4, 0x6B8), word(0x6E8, 0x6BC); // (for rain, which the game never got)
    const auto curve = [&](uint32_t i) { return Curve{ { tyre.base, tyre.at + 0x6EC + i * 0x68 } }; };
    for (uint32_t i = 0; i < 11; i++)
        curve_copy::Copy(curve(i), source.curve(i < TyreSource::kSlipOfPressure ? i : i + 1));
    curve_units::Convert(tyre.gripOfCamberSide, kDegrees);
    curve_units::Convert(tyre.gripOfCamberForward, kDegrees);
    curve_units::Convert(tyre.alignOfLoad, kKgf);

    tyre.inertia = source.inertia * 0.01f;
    for (uint32_t i = 0; i < 4; i++)
        word(0xB68 + i * 4, 0xB74 + i * 4); // the two widths and their grip
    tyre.treadCooling = source.treadCooling;
    tyre.treadHotCooling = source.treadHotCooling;
    tyre.treadHot = source.treadHot;
    tyre.treadCoolingPerSpeed = 1.0f / (source.speedDoubling * kMph);
    tyre.rollingHeat = source.rollingHeat;
    tyre.slidingHeat = source.slidingHeat;
    tyre.wearRate = source.wearRate * source.wear;
    tyre.heatPerSlide = 1.0f / (source.slideDoubling * kMph);
    tyre.heatPerLoad = 1.0f / (source.loadDoubling * kKgf);
    for (uint32_t i = 0; i < 17; i++)
        word(0xB9C + i * 4, 0xBA8 + i * 4); // treadSlip0 to coreToTreadMost
    tyre.camberFull = source.camberFull * kDegrees;
    for (uint32_t i = 0; i < 5; i++)
        word(0xBE4 + i * 4, 0xBF0 + i * 4); // camberShift, and the gauge's four temperatures
}
PHYSICS_MODEL(8266E598, None, 0x0)
{
    Fit(Arg<TyreData>(base, ctx.r3), Arg<TyreSource>(base, ctx.r4), float(ctx.f1.f64));
}
} // namespace tyre_fit
void FitTyre(TyreData tyre, TyreSource source, float pressure) { tyre_fit::Fit(tyre, source, pressure); }
} // namespace physics

PHYSICS_REPLACE(8266E318, physics::tyre_table)
PHYSICS_REPLACE(82675708, physics::curve)
PHYSICS_REPLACE(82675618, physics::curve_copy)
PHYSICS_REPLACE(826756B0, physics::curve_units)
PHYSICS_REPLACE(8266E598, physics::tyre_fit)
