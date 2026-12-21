// The tyre tables: force against slip, a curve per load (built by the game's 8266E318, read by the tyre force).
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
constexpr float kKgf = 0.0980665013f; // kgf in 100 N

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
    Build(TyreTable{ { base, ctx.r3.u32 } }, TyreCurveSource{ { base, ctx.r4.u32 } }, float(ctx.f1.f64), float(ctx.f2.f64));
}
} // namespace tyre_table

namespace curve
{
PHYSICS_BRANCHES
PHYSICS_MODEL(82675708, Float, 0x0)
{
    ctx.f1.f64 = Curve{ { base, ctx.r3.u32 } }(float(ctx.f1.f64));
}
} // namespace curve
} // namespace physics

PHYSICS_REPLACE(8266E318, physics::tyre_table)
PHYSICS_REPLACE(82675708, physics::curve)
