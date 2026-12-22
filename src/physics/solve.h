// Arithmetic the drivetrain, the steering and the tyres need: four equations at once, and tangents.
#pragma once

#include "physics/rotation.h"

namespace physics
{
struct Matrix4
{
    float m[4][4]; // row, column
};
Vector Solve(const Matrix4& a, Vector b); // x in a * x = b

// The C library's own, to the last bit
float Tan(float x);
float Atan(float x);
float Atan2(float y, float x);
} // namespace physics
