// How the front wheels turn for the stick (the game's 82669840): the rate of the steering angle, from its target.
// In ordinary play the target isn't simply the stick's: it is held to the angle the tyres grip best at for the speed, and
// goes past that only slowly, with the stick held right over.
#include "physics/forces.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_82669268); // another way of steering (buttons' bits 1-2 = 1), not written out here
PPC_FUNC(sub_82666880); // a smooth curve through the car's table of steering angles against speed

namespace physics
{
namespace steer_aided
{
PHYSICS_BRANCHES
// Turns towards the target at `most` rad/s, getting up to it at `acceleration`
static void Towards(Car car, Rates rates, float target, float most, float acceleration, float dt)
{
    const float left = target - car.steer;
    car.steerTarget = target;
    const float way = left < 0.0f ? -1.0f : 1.0f;
    IF ((car.steerRate > 0.0f) != (left > 0.0f))
        car.steerRate = 0.0f;
    const float rate = Clamp(MulAdd(way * acceleration, dt, car.steerRate), Lower(-most, most), Higher(-most, most));
    car.steerRate = rate;
    IF (std::fabs(rate) * dt > std::fabs(left)) // there within the step
        car.steerRate = left / dt;
    rates.steer = car.steerRate;
}
// The same without getting up to speed
static void AtOnce(Car car, Rates rates, float target, float speed, float dt)
{
    const float left = target - car.steer;
    car.steerTarget = target;
    float rate;
    IF (!(speed * dt < std::fabs(left)))
        rate = left / dt;
    else
        rate = (left < 0.0f ? -1.0f : 1.0f) * speed;
    rates.steer = rate;
    car.steerRate = rate;
}

// The slip of an axle's two tyres, by how much each carries
static float AxleSlip(Wheel a, Wheel b)
{
    constexpr float kSmall = 1.00000001e-07f;
    const float loadA = a.aeroLoad + a.suspensionLoad, loadB = b.aeroLoad + b.suspensionLoad, both = loadA + loadB;
    return MulAdd(a.slipSideMean, loadA, b.slipSideMean * loadB) / Select(kSmall - both, kSmall, both);
}

static void Turn(Car car, Rates rates, float dt)
{
    const StackFrame frame(car.base, 224);
    const Settings settings(car.base);
    const auto best = [&](float speed) { return CallGame(sub_82666880, car.base, car.at + Car::kSteering, speed); };
    const float ahead = Dot(car.velocity, car.forward), speed = Length(car.velocity);
    const float frontSlip = AxleSlip(car.wheel(0), car.wheel(1)), rearSlip = AxleSlip(car.wheel(2), car.wheel(3));
    const int stick = car.steering;
    const float pushed = float(stick) * 0.00787401572f; // / 127
    const float steer = car.steer;

    // a front tyre slipping the other way than the wheels point: the car is being caught
    bool catching = false;
    IF (steer > 0.0f)
        catching = car.wheel(0).slipSideMean < 0.0f;
    else
        catching = car.wheel(1).slipSideMean > 0.0f;
    const bool rearHolds = !(std::fabs(rearSlip) > settings.steerRearSlip);
    IF (ahead < 2.0f || catching || !rearHolds || (steer > 0.0f && stick <= 0) || (steer < 0.0f && stick >= 0)
        || (steer == 0.0f && stick == 0))
    {
        // slow, catching a slide, or on the way back: the stick's angle, out of all there is
        const float target = pushed * car.steerMost;
        IF (rearHolds)
        {
            float most = car.steerSpeedBack;
            IF ((steer >= 0.0f && target > steer) || (steer <= 0.0f && target < steer))
                most = car.steerSpeedMost;
            car.steerTarget = target;
            Towards(car, rates, target, most, most / car.steerSpeedTime, dt);
        }
        else
            AtOnce(car, rates, target, car.steerSpeedSliding, dt);
        car.steerHeld = 0.0f;
        car.steerExtra = 0.0f;
        return;
    }

    // turning in: the stick's share of the best angle at this speed, and slower at speed
    const float least = car.steerAngleLeast, all = car.steerMost;
    const float angle = Clamp(best(speed), Lower(least, all), Higher(least, all));
    const float wanted = pushed * angle;
    const float slow = car.steerSlowSpeed, fast = car.steerFastSpeed;
    const float bestSlow = best(slow);
    const float bestNow = best(Clamp(speed, Lower(slow, fast), Higher(slow, fast)));
    float most = Ramp(speed, slow, 1.0f, fast, car.steerFastShare) * (bestNow / bestSlow * car.steerSpeedMost);

    const bool over = std::abs(stick) >= 124; // the stick right over
    IF (over)
    {
        IF (!(std::fabs(steer) < SubMul(angle, most, dt)) && std::fabs(frontSlip) < 1.04999995f)
        {
            car.steerHeld = car.steerHeld + dt;
            IF (!(car.steerHeld < 0.0f))
            {
                most = AtMost(most, car.steerSpeedExtra);
                car.steerExtra = MulAdd((wanted < 0.0f ? -1.0f : 1.0f) * most, dt, car.steerExtra);
            }
        }
        else
            car.steerHeld = 0.0f;
    }
    else
    {
        car.steerExtra = 0.0f;
        car.steerHeld = 0.0f;
    }
    float target = Clamp(car.steerExtra + wanted, Lower(-all, all), Higher(-all, all));
    IF (over && ((stick > 0 && target < steer) || (stick < 0 && target > steer)))
        target = steer; // it doesn't come back by itself as the speed rises
    IF (std::fabs(frontSlip) >= settings.steerFrontSlip && steer * frontSlip > 0.0f)
    {
        // the front already slides: no further in
        const float held = AtLeast(std::fabs(steer), least);
        target = Clamp(target, Lower(-held, held), Higher(-held, held));
    }
    Towards(car, rates, target, most, most / car.steerSpeedTime, dt);
}
PHYSICS_MODEL(82668D78, None, 0x0)
{
    Turn(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } }, float(ctx.f1.f64));
}
} // namespace steer_aided

namespace steering
{
PHYSICS_BRANCHES
void Turn(Car car, Rates rates, float dt)
{
    const uint32_t kind = car.buttons >> 1 & 3;
    IF (kind == 0)
        steer_aided::Turn(car, rates, dt);
    else IF (kind == 1)
    {
        t_context->r4.u64 = rates.at;
        CallGame(sub_82669268, car.base, car.at, dt);
    }
    else IF (kind == 2) // straight to where the control points
    {
        const float most = car.steerMost;
        float target = car.steerDirect * most;
        IF (target < -most)
            target = -most;
        IF (target > most)
            target = most;
        const float rate = (target - car.steer) / dt;
        car.steerTarget = target;
        car.steerRate = rate;
        rates.steer = rate;
    }
}
PHYSICS_MODEL(82669840, None, 0x0)
{
    Turn(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } }, float(ctx.f1.f64));
}
} // namespace steering
} // namespace physics

PHYSICS_REPLACE(82668D78, physics::steer_aided)
PHYSICS_REPLACE(82669840, physics::steering)
