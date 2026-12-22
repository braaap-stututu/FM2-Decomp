// What the ground is made of: triangles, the surfaces they have, and those surfaces' bumps.
#pragma once

#include "physics/car.h"

namespace physics
{
namespace triangle
{
bool Within(Contact ground, Vector point, float radius); // whether a point is that near it, seen along its normal
Vector SmoothNormal(Contact ground, Vector point);       // the normal there, between its corners' own
void Copy(Contact to, Contact from);
}
namespace surface_bumps
{
bool Any(Surface surface);
float Height(SurfaceTable table, Surface surface, Vector point); // m, at a point in the world
}
} // namespace physics
