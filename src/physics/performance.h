// What a car can do, as the game itself works it out when it sets the car up (performance.cpp).
#pragma once

#include "physics/car.h"

namespace physics
{
// m/s^2 at a speed (m/s), on a dry, level road with everything intact and the tyres warm
float MostBraking(Car car, float speed, float* front = nullptr, float* rear = nullptr); // and the force on each axle, 100 N
float MostCornering(Car car, float speed, float* front = nullptr, float* rear = nullptr); // and the load on each front and rear wheel then, 100 N
float MostAcceleration(Car car, float speed);

// Torque or power at full throttle against engine speed, at the torque map's speeds, with the car's boosts
struct EngineCurve
{
    static constexpr uint32_t kMost = 151;
    float value[kMost];
    uint32_t count;
    float last; // rad/s
};
void TorqueCurve(Car car, EngineCurve& curve); // 100 Nm
void PowerCurve(Car car, EngineCurve& curve);  // that times rad/s: 100 W
} // namespace physics
