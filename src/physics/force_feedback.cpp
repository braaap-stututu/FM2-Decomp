// What a racing wheel pushes back with (the game's 82663DF0), -1 to 1, once a frame and for the player's car only. Four
// things add up:
//   1. the front tyres turning themselves straight. It grows up to about 0.6 of the slip they grip best at, and is all but
//      gone at 1.4: the wheel goes light as the front lets go
//   2. the engine pulling the wheel aside under power, unevenly left and right (torque steer)
//   3. kicks from rumble strips and rough ground, at random
//   4. a damper, and more push the further the rear slides
// It changes nothing about how the car drives, but it takes from the car's random numbers.
#include "physics/forces.h"
#include "physics/random.h"
#include "physics/rotation.h"

namespace physics
{
namespace force_feedback
{
PHYSICS_BRANCHES
static float Sign(float v) { return v < 0.0f ? -1.0f : 1.0f; }

// How a front tyre's twist about its contact patch is felt, by its slips and load (0-1 each). feel: the surface's share
static float SelfAligning(Wheel wheel, const Settings& settings, float feel, float perDt)
{
    // the slip a moment from now, by how fast it changes
    const float slip = wheel.slipSideMean, last = wheel.slipSideFrameLast, most = settings.SteerTorqueNormSlipVelClamp;
    wheel.slipSideFrameLast = slip;
    const float rate = Clamp((slip - last) * perDt, Lower(-most, most), Higher(-most, most));
    const float soon = MulAdd(rate, settings.SteerTorqueNormSlipAnglePredictTime, slip);
    const TyreData tyre = wheel.tyre;
    const float side = -(tyre.alignOfSideSlip(std::fabs(soon)) * Sign(soon));
    return feel * tyre.alignOfLoad(wheel.suspensionLoadMean) * tyre.alignOfForwardSlip(std::fabs(wheel.slipForwardMean)) * side;
}

// A kick from the ground: every so often a new one, up or down to its strength at a set speed
static void Kick(Car car, Wheel wheel, Surface surface, int kind, float quarterWeight, float dt)
{
    wheel.kickLeft = wheel.kickLeft - dt;
    IF (wheel.kickLeft > 0.0f && (kind == -1 || kind == wheel.kickSurface))
        return;
    IF (!surface || surface.kick < 0.001f)
    {
        wheel.kickLeft = 0.0f;
        wheel.kickNow = 0.0f;
        wheel.kickSpeed = 0.0f;
        wheel.kickTarget = 0.0f;
        wheel.kickSurface = -1;
        return;
    }
    const Vector point = Point(wheel.side, wheel.spring, wheel.placeForward);
    const float speed = Dot(PointVelocity(car, Transform(point, car.orientation())), wheel.forward), size = std::fabs(speed);
    const float bySpeed = Ramp(size, surface.kickSpeed0, surface.kickOfSpeed0, surface.kickSpeed1, surface.kickOfSpeed1);
    const float byLoad = Ramp(wheel.suspensionLoadMean / quarterWeight, surface.kickLoad0, surface.kickOfLoad0, surface.kickLoad1, surface.kickOfLoad1);
    const float fast = Ramp(size, surface.kickOftenSpeed0, 0.0f, surface.kickOftenSpeed1, 1.0f);
    const float shortest = MulAdd(surface.kickTimeLeast1 - surface.kickTimeLeast0, fast, surface.kickTimeLeast0);
    const float longest = MulAdd(surface.kickTimeMost1 - surface.kickTimeMost0, fast, surface.kickTimeMost0);
    wheel.kickSurface = kind;
    wheel.kickLeft = RandomBetween(car, shortest, longest);
    wheel.kickSpeed = surface.kickSpeed;
    wheel.kickTarget = Sign(wheel.side) * surface.kick * byLoad * (bySpeed * Sign(speed));
}

static void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 384);
    IF (car.feelsWheel == 0)
    {
        car.feedback = 0.0f;
        return;
    }
    const Settings settings(car.base);
    const float perDt = 1.0f / dt;
    float twist = 0.0f, load = 0.0f, pull = 0.0f, kicks = 0.0f;
    for (uint32_t i = 0; i < 2; i++)
    {
        const Wheel wheel = car.wheel(i);
        const Contact ground = wheel.ground();
        const Surface surface = ground ? car.surfaces[ground.surface] : Surface{ { car.base, 0 } };
        const int kind = ground ? int(ground.surface) : -1;
        const float own = wheel.suspensionLoadMean, quarterWeight = car.mass * (kGravity * 0.25f);

        const float side = SelfAligning(wheel, settings, surface ? float(surface.feel) : 0.0f, perDt);
        IF (bool(surface))
        {
            load = own + load;
            twist = MulAdd(side, own, twist);

            // torque steer: the drive force, followed with a lag
            const float gees = wheel.forceForwardMean / quarterWeight, drive = Pick(-gees, 0.0f, gees);
            float lag = (i == 0 ? car.torqueSteerLeft : car.torqueSteerRight) * settings.TorqueSteerLagSpeedAccel;
            IF (!(drive > wheel.torqueSteer))
                lag = settings.TorqueSteerLagSpeedDecel;
            const float felt = Approach(wheel.torqueSteer, drive, lag * dt);
            wheel.torqueSteer = felt;
            const float torque = Ramp(felt, settings.TorqueSteerAccelGees0, settings.TorqueSteerAccelGeesTorque0, settings.TorqueSteerAccelGees1, settings.TorqueSteerAccelGeesTorque1);
            pull = MulAdd(torque * surface.feel, Sign(wheel.side), pull);
        }

        Kick(car, wheel, surface, kind, quarterWeight, dt);
        wheel.kickNow = Approach(wheel.kickNow, wheel.kickTarget, wheel.kickSpeed * dt);
        kicks = wheel.kickNow + kicks;
    }
    const float aligning = load > 0.00001f ? twist / load : 0.0f;

    // how fast the player turns the wheel: the mean of three frames, in half turns a second
    const float most = settings.SteerTorqueClamp, mostPull = settings.TorqueSteerTorqueClamp;
    const auto within = [](float v, float limit) { return Clamp(v, Lower(-limit, limit), Higher(-limit, limit)); };
    const float place = Ramp(float(car.askedSteering), -127.0f, -1.0f, 127.0f, 1.0f), placeLast = car.wheelPlace;
    car.feedbackParts[0] = 0.0f, car.feedbackParts[1] = 0.0f, car.feedbackParts[2] = 0.0f;
    car.wheelPlace = place;
    car.wheelSpeeds[car.wheelSpeedNext] = (place - placeLast) * perDt;
    float torque = within(within(pull, mostPull) + aligning, most);
    float turning = 0.0f;
    int k = car.wheelSpeedNext;
    for (int n = 0; n < 3; n++, k--)
    {
        if (k < 0)
            k = 2;
        turning = car.wheelSpeeds[k] + turning;
    }
    turning = turning * 0.33333334f;
    car.wheelSpeedNext = (uint32_t(car.wheelSpeedNext) + 1) % 3;

    // smoothed by a spring that doesn't overshoot (solved for the end of the frame, so that it stays stable)
    IF (settings.SteerTorqueShouldSmooth != 0)
    {
        const float spring = settings.SteerTorqueSmoothSpringK, damper = Sqrt(spring) * 2.0f, speed = car.feedbackSpeed, from = car.feedbackSmooth;
        const float push = MulSub(torque - from, spring, damper * speed * (dt + 1.0f)) * dt;
        car.feedbackSpeed = push / (MulAdd(spring, dt, damper) * dt) + speed;
        torque = MulAdd(car.feedbackSpeed, dt, from);
    }
    car.feedbackSmooth = torque;

    // the wheel turning the way it is pushed: a damper, which never turns the push round
    IF (turning * torque > 0.0f)
    {
        const float size = std::fabs(torque);
        const float damping = Ramp(std::fabs(turning), settings.SteerTorqueSameDirDampingSteerVel0, settings.SteerTorqueSameDirDamping0,
                                   settings.SteerTorqueSameDirDampingSteerVel1, settings.SteerTorqueSameDirDamping1);
        torque = within(-(damping * turning), size) + torque;
    }

    // stronger the more the rear slides, while the wheel is turned against the push
    const float against = torque < 0.0f ? place : -place;
    const float scale = Ramp(against, settings.SteerTorqueWheelPos0, settings.SteerTorqueWheelPosScale0, settings.SteerTorqueWheelPos1, settings.SteerTorqueWheelPosScale1);
    const float rear = std::fabs((car.wheel(3).slipSideMean + car.wheel(2).slipSideMean) * 0.5f);
    const float sliding = Ramp(rear, settings.SteerTorqueWheelPosScaleRearSlip0, scale, settings.SteerTorqueWheelPosScaleRearSlip1, 1.0f);
    car.feedback = Clamp((within(sliding * torque, most) + car.feedbackParts[1]) + kicks, -1.0f, 1.0f);
}
PHYSICS_MODEL(82663DF0, None, 0x0)
{
    Update(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace force_feedback
void ForceFeedback(Car car, float dt) { force_feedback::Update(car, dt); }
} // namespace physics

PHYSICS_REPLACE(82663DF0, physics::force_feedback)
