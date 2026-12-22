// The forces on the car, a file each: 100 N and 100 Nm, in world axes.
#pragma once

#include "physics/car.h"

namespace physics
{
struct ForceOut : Object
{
    FIELD(float, value, 0x0);
};
float EngineTorque(Engine engine, float throttle, float speed); // drivetrain.cpp: from its torque map, 100 Nm
// A turbo's or supercharger's factor on the torque, more or less of it at this engine speed
inline float BoostAt(float factor, float speed, float low, float lowShare, float high, float highShare, Place at = Place::current())
{
    return Ramp(speed, low, MulAdd(lowShare, factor - 1.0f, 1.0f), high, MulAdd(highShare, factor - 1.0f, 1.0f), at);
}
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
namespace geometry
{
void Place(Car car, uint32_t wheel);
}
namespace gearbox
{
uint32_t GearFor(Car car); // the gear for the car's speed
}
namespace before_frame
{
void Update(Car car, float dt); // gearbox.cpp
}
namespace shown
{
void Update(Car car, float dt);
}
namespace tyre_heat
{
void Update(Car car, Wheel wheel, float dt);
}
namespace before_substep
{
void Update(Car car, float dt); // controls.cpp
}
namespace gusts
{
void Update(Car car, float dt);
}
namespace judder
{
void Update(Car car, float dt);
}
namespace turbo
{
void Update(Car car, float dt);
}
namespace supercharger
{
void Update(Car car, float dt);
}
namespace coasting_throttle
{
float Find(Engine engine); // drivetrain.cpp
}
namespace engine_from_wheels
{
void Update(Car car); // assists.cpp
}
void FindGround(Car car, uint32_t list, uint32_t count, uint32_t wheel, bool held); // contact.cpp
void StepCar(Car car, float dt);                   // step.cpp: a frame of one car
void StepElsewhere(Car car, float dt);
void Slipstream(uint8_t* base, uint32_t world);    // drafting.cpp
void TurnInertia(Car car);                         // state.cpp: its inertia in the world's axes, as it stands now
void ForceFeedback(Car car, float dt); // force_feedback.cpp
namespace assists
{
void Update(Car car, float dt);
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
