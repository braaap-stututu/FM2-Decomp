// What the game leaves to chance: gusts of wind (8265D340) and tyres juddering as they slide (826633D0). Neither is there
// for cars on the assist preset (the AI's), nor with noWheelspin.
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
    IF (!(car.noWheelspin == 0 && settings.flag(0x21C) != 0 && car.assistPreset == 0))
    {
        car.windForceOut.none();
        return;
    }
    IF (car.gustLeft == 0.0f)
    {
        const float fast = Ramp(Length(car.velocity), settings.value(0x220), 0.0f, settings.value(0x224), 1.0f);
        const float strength = fast * fast;
        const float wait = MulAdd(settings.value(0x22C) - settings.value(0x228), strength, settings.value(0x228));
        IF (Random01(car) * wait < dt)
        {
            const Out gust = car.gust, arm = car.windArmOut;
            gust.axis[0] = RandomBetween(car, settings.value(0x238), settings.value(0x23C));
            gust.axis[1] = RandomBetween(car, settings.value(0x240), settings.value(0x244));
            gust.axis[2] = RandomBetween(car, settings.value(0x248), settings.value(0x24C));
            gust.all = gust.all * (car.gustScale * car.mass * strength * kGravity);
            // where it pushes: somewhere between the wheels
            const float across = RandomBetween(car, settings.value(0x250), settings.value(0x254));
            float reach = -car.wheel(0).side;
            IF (across > 0.0f)
                reach = car.wheel(1).side;
            arm.axis[0] = reach * across;
            arm.axis[1] = 0.0f;
            const float along = RandomBetween(car, settings.value(0x258), settings.value(0x25C));
            reach = -car.wheel(3).placeForward;
            IF (along > 0.0f)
                reach = car.wheel(0).placeForward;
            arm.axis[2] = reach * along;
            const float length = MulAdd(settings.value(0x234) - settings.value(0x230), strength, settings.value(0x230));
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
    IF (!(car.noWheelspin == 0 && settings.flag(0x260) != 0 && car.assistPreset == 0))
    {
        for (uint32_t i = 0; i < 4; i++)
            car.wheel(i).loadScale = 1.0f;
        return;
    }
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float sliding = Ramp(wheel.slipMean, settings.value(0x264), 0.0f, settings.value(0x268), 1.0f);
        float share = 0.0f;
        IF (wheel.touching && !(car.surfaces[wheel.contactData.surface].grip < 0.949999988f))
            share = settings.value(0x278) * sliding;
        IF (!(wheel.judderTime < wheel.judderPeriod * 0.5f))
        {
            wheel.judderTime = 0.0f;
            IF (wheel.judderWay > 0.0f)
                wheel.judderWay = -0.899999976f;
            else
            {
                wheel.judderWay = 1.10000002f;
                const float uneven = settings.value(0x274);
                const float period = MulAdd(settings.value(0x270) - settings.value(0x26C), sliding, settings.value(0x26C));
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
