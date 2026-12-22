// What moves, copied out of the car for a substep.
#pragma once

#include "physics/car.h"

namespace physics
{
struct WheelState : Object
{
    FIELD(float, spring, 0x0);
    FIELD(float, spin, 0x4);
    FIELD(float, angle, 0x8);
};
struct State : Object
{
    VECTOR(position, 0x0);
    static constexpr uint32_t kOrientation = 0x10; // Matrix
    VECTOR(velocity, 0x40);
    VECTOR(angularMomentum, 0x50);
    VECTOR(angularVelocity, 0x60);
    FIELD(float, steer, 0x70);
    FIELD(float, steerWheel, 0x74);
    FIELD(float, engineSpeed, 0x78);
    FIELD(float, clutchPedal, 0x7C);
    WheelState wheel(uint32_t i) const { return WheelState{ { base, at + 0x80 + i * 12 } }; }
};

namespace save_state
{
void Save(Car car, State state);
}
namespace load_state
{
void Load(Car car, State state);
}
namespace derived
{
void Update(Car car);
}
namespace integrate
{
void Step(Car car, State to, State from, Rates rates, float dt);
}
} // namespace physics
