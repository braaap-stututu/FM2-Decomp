// The tyre force (the game's 826660C8): a load and the contact patch's velocity in, a forward and a side force out.
// Each way has a table of friction against slip, a curve per load. Slips are measured in shares of the slip the tyre
// peaks at, so forward and side slip combine into one (the friction ellipse), which is looked up in both tables.
#include "physics/tyre_table.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_8242D888); // atan2

namespace physics::tyre_force
{
struct Force : Object
{
    FIELD(float, value, 0x0);
};

static float Sign(float v) { return v < 0.0f ? 1.0f : -1.0f; } // the way the force pushes: against the sliding

static float Atan2(uint8_t* base, float y, float x) { return CallGame(sub_8242D888, base, t_context->r3.u32, y, x); }

PHYSICS_BRANCHES

// wanted: the load (100 N); ahead, side: the wheel's velocity over the ground, along and across it; sliding: the
// contact patch's velocity along the wheel (m/s)
static void Compute(Car car, Wheel wheel, Force forwardOut, Force sideOut, float wanted, float ahead, float side, float sliding)
{
    const TyreData tyre = wheel.tyre;
    const TyreTable forwardTable{ { car.base, tyre.at + TyreData::kForwardTable } };
    const TyreTable sideTable{ { car.base, tyre.at + TyreData::kSideTable } };
    const Surface surface = car.surfaces[wheel.contactData.surface];

    const float grip = wheel.gripAllScale * wheel.gripAll * surface.grip;
    const float forwardGrip = wheel.gripForwardScale * wheel.gripForward * grip;
    const float sideGrip = car.wheel(0).tyre.sideGrip * wheel.gripSide * grip;

    const float aheadSign = Sign(ahead), slidingSign = Sign(sliding), sideSign = Sign(side);
    const float aheadSpeed = std::fabs(ahead), sideSpeed = std::fabs(side);
    float slidingSpeed = std::fabs(sliding);

    const LoadSpot forwardLoad(forwardTable, wanted), sideLoad(sideTable, wanted);

    // the slip each way peaks at; loose ground moves both towards its own
    const float forwardPeak = forwardLoad.slipAtPeak(forwardTable), sidePeak = sideLoad.slipAtPeak(sideTable);
    const float loose = MulAdd(surface.loosePeak * kDegrees / sidePeak - 1.0f, surface.looseness, 1.0f);

    // forward slip: the slip ratio (over at least 6 m/s), in shares of its peak
    const float ratio = slidingSpeed / Select(aheadSpeed - 6.0f, aheadSpeed, 6.0f);
    wheel.slipRatioNow = ratio;
    float forwardSlip = ratio / (loose * forwardPeak);
    IF (car.noWheelspin != 0 && forwardSlip > 1.0f && wheel.spin * slidingSign >= 0.0f
        && (car.driven == 2 || wheel.at == car.driveWheel(0).at || wheel.at == car.driveWheel(1).at))
    {
        // hold a driven wheel at the peak: take the spin past it off
        const float keep = 1.0f / forwardSlip;
        forwardSlip = 1.0f;
        const float taken = (keep - 1.0f) * slidingSign * slidingSpeed * wheel.perRadius;
        slidingSpeed = keep * slidingSpeed;
        wheel.spin = wheel.spin + taken;
        IF (car.spinTaken != 0)
        {
            const uint32_t at = car.spinTaken + (wheel.index + 11) * 12;
            lift::Store<float>(car.base, at, lift::Load<float>(car.base, at) + taken);
        }
    }

    // side slip: the slip angle in shares of its peak. Under 1 m/s an angle means little: there, and wholly under
    // 0.7 m/s, the side speed over 0.7 m/s stands in for it
    const float loosePeak = loose * sidePeak;
    const float speedSquared = MulAdd(aheadSpeed, aheadSpeed, sideSpeed * sideSpeed);
    float sideSlip;
    IF (speedSquared > 1.0f)
        sideSlip = Atan2(car.base, sideSpeed, aheadSpeed) / loosePeak;
    else
    {
        const float slow = sideSpeed * 1.42857146f;
        IF (speedSquared < 0.48999998f)
            sideSlip = slow;
        else
        {
            const float angle = Atan2(car.base, sideSpeed, aheadSpeed) / loosePeak;
            sideSlip = MulAdd((angle - slow) * (Sqrt(speedSquared) - 0.699999988f), 3.33333325f, slow);
        }
    }

    // both together
    wheel.slipAngleNow = sideSlip * loosePeak * sideSign;
    const float slip = Sqrt(MulAdd(sideSlip, sideSlip, forwardSlip * forwardSlip));
    const float together = Select(9.99999975e-05f - slip, 9.99999975e-05f, slip);
    const float weight = car.mass * kGravity;
    wheel.loadShare = wanted * 4.0f / weight;

    const float forwardFriction = forwardLoad.friction(forwardTable, together * forwardPeak);
    forwardOut.value = forwardFriction * (1.0f / together * forwardSlip) * forwardLoad.load * slidingSign * forwardGrip;
    wheel.forwardFriction = forwardFriction;
    wheel.forwardForceShare = forwardOut.value * 4.0f / weight;

    const float sideFriction = sideLoad.friction(sideTable, together * sidePeak);
    sideOut.value = sideFriction * (1.0f / together * sideSlip) * sideLoad.load * sideSign * sideGrip;
    wheel.sideFriction = sideFriction;
    wheel.sideForceShare = sideOut.value * 4.0f / weight;

    IF (wheel.index >= 2)
    {
        const float bySlip = Ramp(std::fabs(sideSlip), car.rearHoldSlip, car.rearHold, car.rearHoldSlipNone, 1.0f);
        const float from = car.rearHoldSteer, to = car.rearHoldSteerNone;
        const float lo = Select(from - to, to, from), hi = Select(from - to, from, to);
        const float steer = std::fabs(car.steer);
        const float steered = Select(lo - steer, 0.0f, Select(steer - hi, 1.0f, (steer - lo) / (hi - lo)));
        sideOut.value = MulAdd(steered, 1.0f - bySlip, bySlip) * sideOut.value;
    }

    wheel.peakForward = forwardLoad.peak(forwardTable) * forwardLoad.load * forwardGrip;
    wheel.slipForwardShare = forwardSlip * slidingSign;
    wheel.slipSideShare = sideSlip * sideSign;
    wheel.peakSide = sideLoad.peak(sideTable) * sideLoad.load * sideGrip;
    wheel.forceForward = forwardOut.value;
    wheel.forceSide = sideOut.value;
    wheel.forceValid = 1;
    wheel.slipShare = together;
    wheel.slideSide = -(sideSign * sideSpeed);
    wheel.groundSpeed = -(aheadSign * aheadSpeed);
    wheel.slideForward = -(slidingSign * slidingSpeed);
}

PHYSICS_MODEL(826660C8, None, 0x0)
{
    Compute(Car{ { base, ctx.r3.u32 } }, Wheel{ { base, ctx.r4.u32 } }, Force{ { base, ctx.r9.u32 } }, Force{ { base, ctx.r10.u32 } },
            float(ctx.f1.f64), float(ctx.f2.f64), float(ctx.f3.f64), float(ctx.f4.f64));
}
} // namespace physics::tyre_force

PHYSICS_REPLACE(826660C8, physics::tyre_force)
