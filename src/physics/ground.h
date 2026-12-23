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
namespace track
{
// The triangles near a box (its least corner, then its highest), as pointers into the game's memory at `found`: how many
uint32_t Near(uint8_t* base, uint32_t world, uint32_t box, uint32_t most, uint32_t found);
// The ground straight above or below a point, the nearest within a distance (m), if it is no steeper than leastUp: `on` is
// the point on it (the point itself if there is none)
Contact Ground(uint8_t* base, uint32_t world, Vector point, float within, float leastUp, Vector& on);
}
} // namespace physics
