// How the front wheels turn for the stick or a racing wheel (the game's 82669840): the rate of the steering angle, from its
// target. With a pad the target isn't simply the stick's: it is held to the angle the tyres grip best at for the speed, and
// goes past that only slowly, with the stick held right over.
#include "physics/forces.h"

#include "ppc_recomp_shared.h"

namespace physics
{
namespace best_angle
{
PHYSICS_BRANCHES
// The angle the front tyres grip best at, by speed
PHYSICS_MODEL(82666880, Float, 0x0)
{
    ctx.f1.f64 = Car{ { base, ctx.r3.u32 - Car::kSteering } }.steerBest(float(ctx.f1.f64));
}
} // namespace best_angle

namespace steer_at_once
{
PHYSICS_BRANCHES
// Turns towards the target at `speed` rad/s, or gets there within the step (the game's 8265F690)
void Turn(Car car, Rates rates, float target, float speed, float dt)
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
} // namespace steer_at_once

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
    const auto best = [&](float speed) { return car.steerBest(speed); };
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
    const bool rearHolds = !(std::fabs(rearSlip) > settings.NormRearSlipAngleToCountersteer);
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
            steer_at_once::Turn(car, rates, target, car.steerSpeedSliding, dt);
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
    IF (std::fabs(frontSlip) >= settings.SteerFrictionClamp && steer * frontSlip > 0.0f)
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

// With a racing wheel: no limit from the tyres' grip, only less angle at speed (82669268)
namespace steer_wheel
{
PHYSICS_BRANCHES
constexpr float kSpeed = 12.566371f; // rad/s, two turns a second: as good as at once
constexpr uint32_t kMapping = 0x829B6730; // which of the two ways: 1 in the game's image

// Straightening up, catching a slide or slow: nothing to hold back
static bool ComingBack(Car car, float ahead)
{
    const float steer = car.steer;
    const int wheel = car.steering;
    bool catching = false;
    IF (steer > 0.0f)
        catching = car.wheel(0).slipSideMean < 0.0f;
    else
        catching = car.wheel(1).slipSideMean > 0.0f;
    IF (ahead < 2.0f || catching || (steer > 0.0f && wheel <= 0) || (steer < 0.0f && wheel >= 0) || (steer == 0.0f && wheel == 0))
        return true;
    return false;
}

// WheelMapping: the wheel turned a little does less than its share, and at speed there is less angle in all
static float Mapped(Car car, Settings settings, float ahead, float speed, float turned)
{
    const float amount = std::fabs(turned), way = turned < 0.0f ? -1.0f : 1.0f;
    float share;
    IF (amount > settings.WheelMapNormSteerInput1)
        share = Ramp(amount, settings.WheelMapNormSteerInput1, settings.WheelMapNormSteerOutput1, 1.0f, 1.0f);
    else
        share = Ramp(amount, 0.0f, 0.0f, settings.WheelMapNormSteerInput1, settings.WheelMapNormSteerOutput1);
    share = share * way;

    const float all = car.steerMost, lo = Lower(-all, all), hi = Higher(-all, all);
    IF (ComingBack(car, ahead))
        return Clamp(all * share, lo, hi);
    const float scale = Ramp(speed, settings.WheelMapSteerSpeed0, settings.WheelMapSteerScale0, settings.WheelMapSteerSpeed1, settings.WheelMapSteerScale1);
    return Clamp(scale * all * share, lo, hi);
}

// SteeringWheelFilter, the older way: held to the angle the tyres grip best at, as with a pad, times a factor for speed
static float Filtered(Car car, Settings settings, float ahead, float speed, float turned, float dt)
{
    const float all = car.steerMost, lo = Lower(-all, all), hi = Higher(-all, all);
    const float scale = Ramp(speed, settings.WheelFilterSpeed0, settings.WheelFilterControlScale0, settings.WheelFilterSpeed1, settings.WheelFilterControlScale1);
    IF (ComingBack(car, ahead))
    {
        const float back = Ramp(speed, settings.WheelFilterCorrectSpeed0, settings.WheelFilterCorrectControlScale0, settings.WheelFilterCorrectSpeed1, settings.WheelFilterCorrectControlScale1);
        car.steerHeld = 0.0f;
        car.steerExtra = 0.0f;
        return Clamp(back * all * turned, lo, hi);
    }
    const float frontSlip = (car.wheel(1).slipSideMean + car.wheel(0).slipSideMean) * 0.5f;
    const float best = car.steerBest(speed), least = car.steerAngleLeast;
    const float angle = Clamp(best * scale, Lower(least, all), Higher(least, all));
    const float wanted = angle * turned;
    const int wheel = car.steering;
    const bool over = std::abs(wheel) >= 124;
    IF (over)
    {
        IF (!(std::fabs(car.steer) < SubMul(angle, dt, kSpeed)) && std::fabs(frontSlip) < 1.04999995f)
        {
            car.steerHeld = car.steerHeld + dt;
            IF (!(car.steerHeld < 0.0f))
                car.steerExtra = MulAdd((wanted < 0.0f ? -1.0f : 1.0f) * dt, kSpeed, car.steerExtra);
        }
        else
            car.steerHeld = 0.0f;
    }
    else
    {
        car.steerHeld = 0.0f;
        car.steerExtra = 0.0f;
    }
    float target = Clamp(car.steerExtra + wanted, lo, hi);
    IF (over && ((wheel > 0 && target < car.steer) || (wheel < 0 && target > car.steer)))
        target = car.steer; // it doesn't come back by itself as the speed rises
    return target;
}

static void Turn(Car car, Rates rates, float dt)
{
    const StackFrame frame(car.base, 208);
    const Settings settings(car.base);
    const float ahead = Dot(car.velocity, car.forward), speed = Length(car.velocity);
    const float turned = float(int(car.steering)) * 0.00787401572f; // / 127
    float target;
    IF (lift::Load<uint8_t>(car.base, kMapping) != 0)
        target = Mapped(car, settings, ahead, speed, turned);
    else
        target = Filtered(car, settings, ahead, speed, turned, dt);
    steer_at_once::Turn(car, rates, target, kSpeed, dt);
}
PHYSICS_MODEL(82669268, None, 0x0)
{
    Turn(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } }, float(ctx.f1.f64));
}
} // namespace steer_wheel

namespace steering
{
PHYSICS_BRANCHES
void Turn(Car car, Rates rates, float dt)
{
    const uint32_t kind = car.buttons >> 1 & 3;
    IF (kind == 0) // a pad
        steer_aided::Turn(car, rates, dt);
    else IF (kind == 1)
        steer_wheel::Turn(car, rates, dt);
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

PHYSICS_REPLACE(82666880, physics::best_angle)
PHYSICS_REPLACE(82668D78, physics::steer_aided)
PHYSICS_REPLACE(82669268, physics::steer_wheel)
PHYSICS_REPLACE(82669840, physics::steering)
