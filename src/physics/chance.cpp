// What the game leaves to chance: gusts of wind (8265D340) and tyres juddering as they slide (826633D0). Neither is there
// for the AI's cars, nor with noWheelspin.
#include "physics/forces.h"
#include "physics/random.h"

namespace physics
{
namespace gusts
{
PHYSICS_BRANCHES
// A gust is a force from somewhere for a while, more often, longer and stronger (by the square) with speed
void Update(Car car, float dt)
{
    const Settings settings(car.base);
    IF (!(car.noWheelspin == 0 && settings.WindIsOn != 0 && car.isAI == 0))
    {
        car.windForceOut.none();
        return;
    }
    IF (car.gustLeft == 0.0f)
    {
        const float fast = Ramp(Length(car.velocity), settings.WindSpeed0, 0.0f, settings.WindSpeed1, 1.0f);
        const float strength = fast * fast;
        const float wait = MulAdd(settings.WindFreq1 - settings.WindFreq0, strength, settings.WindFreq0);
        IF (Random01(car) * wait < dt)
        {
            const Out gust = car.gust, arm = car.windArmOut;
            gust.axis[0] = RandomBetween(car, settings.WindForceXMin1, settings.WindForceXMax1);
            gust.axis[1] = RandomBetween(car, settings.WindForceYMin1, settings.WindForceYMax1);
            gust.axis[2] = RandomBetween(car, settings.WindForceZMin1, settings.WindForceZMax1);
            gust.all = gust.all * (car.gustScale * car.mass * strength * kGravity);
            // where it pushes: somewhere between the wheels
            const float across = RandomBetween(car, settings.WindForceAppliedNormXMin, settings.WindForceAppliedNormXMax);
            float reach = -car.wheel(0).side;
            IF (across > 0.0f)
                reach = car.wheel(1).side;
            arm.axis[0] = reach * across;
            arm.axis[1] = 0.0f;
            const float along = RandomBetween(car, settings.WindForceAppliedNormZMin, settings.WindForceAppliedNormZMax);
            reach = -car.wheel(3).placeForward;
            IF (along > 0.0f)
                reach = car.wheel(0).placeForward;
            arm.axis[2] = reach * along;
            const float length = MulAdd(settings.WindDuration1 - settings.WindDuration0, strength, settings.WindDuration0);
            car.gustLength = length;
            car.gustLeft = length;
        }
    }
    IF (car.gustLeft > 0.0f)
    {
        const float left = car.gustLeft - dt;
        car.windForce = car.gust.all * One(); // (this flushes denormals)
        car.gustLeft = Select(-left, 0.0f, left);
    }
    else
        car.windForceOut.none();
}
PHYSICS_MODEL(8265D340, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace gusts

namespace judder
{
PHYSICS_BRANCHES
// A tyre sliding over a surface with grip lets go and catches: its load goes up and down by a share, in a square wave
// whose speed goes by the slip
void Update(Car car, float dt)
{
    const Settings settings(car.base);
    IF (!(car.noWheelspin == 0 && settings.SlidingIsOn != 0 && car.isAI == 0))
    {
        for (uint32_t i = 0; i < 4; i++)
            car.wheel(i).loadScale = 1.0f;
        return;
    }
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float sliding = Ramp(wheel.slipMean, settings.SlidingFriction0, 0.0f, settings.SlidingFriction1, 1.0f);
        float share = 0.0f;
        IF (wheel.touching && !(car.surfaces[wheel.contactData.surface].grip < 0.949999988f))
            share = settings.SlidingScale1 * sliding;
        IF (!(wheel.judderTime < wheel.judderPeriod * 0.5f))
        {
            wheel.judderTime = 0.0f;
            IF (wheel.judderWay > 0.0f)
                wheel.judderWay = -0.899999976f;
            else
            {
                wheel.judderWay = 1.10000002f;
                const float uneven = settings.SlidingDurationRandScale;
                const float period = MulAdd(settings.SlidingDuration1 - settings.SlidingDuration0, sliding, settings.SlidingDuration0);
                wheel.judderPeriod = RandomBetween(car, (1.0f - uneven) * period, (uneven + 1.0f) * period);
            }
        }
        wheel.judderTime = dt + wheel.judderTime;
        wheel.loadScale = MulAdd(wheel.judderWay, share, 1.0f);
    }
}
PHYSICS_MODEL(826633D0, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace judder
} // namespace physics

PHYSICS_REPLACE(8265D340, physics::gusts)
PHYSICS_REPLACE(826633D0, physics::judder)
