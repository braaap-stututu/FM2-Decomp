// The forces on the car, a file each: 100 N and 100 Nm, in world axes.
#pragma once

#include "physics/car.h"

namespace physics
{
struct ForceOut : Object
{
    FIELD(float, value, 0x0);
};
namespace tyre_force
{
void Compute(Car car, Wheel wheel, ForceOut forwardOut, ForceOut sideOut, float wanted, float ahead, float side, float sliding);
}
namespace suspension
{
void Force(Car car, Out force, Out torque, Wheel wheel);
}
namespace aero
{
void Force(Car car, Out force, Out torque);
}
namespace forces
{
void Sum(Car car, Out force, Out torque, float dt);
}
namespace contact
{
void Follow(Car car, uint32_t wheel);
}
namespace steering
{
void Turn(Car car, Rates rates, float dt);
}
namespace drivetrain
{
void Accelerate(Car car, Rates rates); // two-wheel drive
}
namespace drivetrain_4wd
{
void Accelerate(Car car, Rates rates);
}
} // namespace physics
