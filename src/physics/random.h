// A car's own random numbers: the C library's old generator, its state in the car.
#pragma once

#include "physics/car.h"

namespace physics
{
inline float Random01(Car car) // (the game's 8259A2C0)
{
    const uint32_t at = car.at + Car::kRandom, next = lift::Load<uint32_t>(car.base, at) * 0x41C64E6D + 12345;
    lift::Store<uint32_t>(car.base, at, next);
    return float(next >> 16 & 0x7FFF) * 3.05185094e-05f;
}
inline float RandomBetween(Car car, float low, float high) { return MulAdd(Random01(car), high - low, low); } // (8259A300)
} // namespace physics
