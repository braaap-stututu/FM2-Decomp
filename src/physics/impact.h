// Two bodies hitting each other: a car and another car, a wall or a thing by the road.
#pragma once

#include "physics/rotation.h"

namespace physics
{
// Whatever can be hit (the game's CCollObj). A Car is one, so the offsets are the same
struct Body : Object
{
    VECTOR(position, 0x10);
    VECTOR(right, 0x20);
    VECTOR(up, 0x30);
    VECTOR(forward, 0x40);
    VECTOR(velocity, 0x50);
    VECTOR(angularVelocity, 0x60);
    VECTOR(angularMomentum, 0x70);
    static constexpr uint32_t kOrientation = 0x20, kWorldInverseInertia = 0xB0; // Matrix
    FIELD(float, mass, 0xE0);
    FIELD(float, perMass, 0xE4);
    FIELD(uint32_t, world, 0x160);
    FIELD(float, radius, 0x168);     // m: nothing of it is further from its position
    VECTOR(boxCentre, 0x490);        // its box, in its own axes
    VECTOR(boxHalf, 0x4A0);          // half its width, height and length
    FIELD(uint32_t, surface, 0x4B0); // what it is made of
    FIELD(int32_t, simulated, 0x4D0); // 0: here; 2: not hit at all
    FIELD(uint8_t, fixed, 0x4D8);    // hits don't move it
};
// Where and how two bodies touch
struct Touch : Object
{
    VECTOR(armA, 0x0);         // the place, from each one's position
    VECTOR(armB, 0x10);
    VECTOR(normal, 0x20);      // from b to a
    FIELD(float, depth, 0x30); // m, how far they are inside each other
    FIELD(float, bounce, 0x34); // 0: they stay together, 1: they part as fast as they met
};
// What a hit does to one of them
struct Push : Object
{
    VECTOR(impulse, 0x0); // 100 kg m/s
    VECTOR(torque, 0x10);
    VECTOR(place, 0x20);  // of the hit, in the body's own axes
    VECTOR(move, 0x30);   // m, out of the other
};
} // namespace physics
