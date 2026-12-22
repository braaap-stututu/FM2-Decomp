// The suspension force of one wheel (the game's 82665D18): spring, anti-roll bar, bump stop and damper, along the
// ground's normal.
#include "physics/forces.h"

namespace physics::suspension
{
constexpr float kMostPull = -0.4903325f; // -g / 20, per car mass

PHYSICS_BRANCHES
void Force(Car car, Out force, Out torque, Wheel wheel)
{
    for (int i = 2; i >= 0; i--)
        force.axis[i] = 0.0f, torque.axis[i] = 0.0f;
    wheel.springForce = 0.0f;
    wheel.suspensionLoad = 0.0f;
    IF (!wheel.touching)
        return;
    const Vector normal = wheel.groundNormal;
    const Vector patch = (wheel.hub - wheel.up * wheel.radius) - car.position; // where the tyre meets the ground
    const Vector velocity = PointVelocity(car, patch);
    const float upright = Dot(normal, car.up); // 1 with the car flat on the ground
    IF (!(upright > 0.0f))
        return; // on its roof

    // the damper: opening against the rebound rate, closing against the bump rate
    const float opening = Dot(velocity, normal);
    float damping;
    IF (opening > 0.0f)
        damping = wheel.reboundDamping;
    else
        damping = MulAdd(wheel.bumpDamping - wheel.bumpDampingLeaned, upright, wheel.bumpDampingLeaned);
    IF (car.isAI == 0)
        damping = wheel.damperHealth * damping;
    const float damper = opening * damping;

    const float spring = (wheel.spring - wheel.springRest) * upright * wheel.springRate;
    wheel.springForce = spring;
    float held = MulAdd(wheel.antiRollForce, upright, spring);
    float damped = MulAdd(wheel.antiRollDamping, upright, -damper);
    IF (wheel.bumpStopDepth > 0.0001f)
    {
        const float stop = wheel.bumpStopRate * wheel.bumpStopDepth;
        wheel.springForce = wheel.springForce + stop;
        held = stop + held;
        damped = MulAdd(Select(opening, 0.0f, -opening), wheel.bumpStopDamping, damped);
    }
    const float a = -wheel.reboundForceMost, b = wheel.bumpForceMost;
    damped = Clamp(damped, Lower(a, b), Higher(a, b));

    float total = damped + held;
    IF (total > 0.0f)
        total = wheel.loadScale * total;
    // a wheel never pulls its corner down by more than a twentieth of the car's weight
    total = AtLeast(total, car.mass * kMostPull);
    wheel.suspensionLoad = Select(total, total, 0.0f);
    const Vector push = normal * total;
    force.all = push;
    torque.all = Cross(patch, push);
}

PHYSICS_MODEL(82665D18, None, 0x0)
{
    Force(Arg<Car>(base, ctx.r3), Arg<Out>(base, ctx.r4), Arg<Out>(base, ctx.r5), Arg<Wheel>(base, ctx.r6));
}
} // namespace physics::suspension

PHYSICS_REPLACE(82665D18, physics::suspension)
