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
    FIELD(int32_t, isCar, 0x164);
    // spheres that cover it, which are tried against the track (walls.cpp), and a box round them
    FIELD(uint32_t, spheres, 0x16C);
    float sphereRadius(uint32_t i) const { return lift::Load<float>(base, at + 0x170 + i * 32); }
    Vector sphereCentre(uint32_t i) const { return { lift::LoadV(base, at + 0x180 + i * 32) }; }
    VECTOR(spheresCentre, 0x470);
    VECTOR(spheresHalf, 0x480);
    VECTOR(movedOut, 0x4C0);         // how far hits have moved it this frame
    VECTOR(boxCentre, 0x490);        // its box, in its own axes
    VECTOR(boxHalf, 0x4A0);          // half its width, height and length
    FIELD(uint32_t, surface, 0x4B0); // what it is made of
    FIELD(int32_t, simulated, 0x4D0); // 0: here; 2: not hit at all
    FIELD(uint8_t, fixed, 0x4D8);    // hits don't move it
};
// A face of a body: up to eight corners, and the way it faces
struct Face : Object
{
    FIELD(uint8_t, corners, 0x0);
    Vector corner(uint32_t i) const { return { lift::LoadV(base, lift::Load<uint32_t>(base, at + 4 + i * 4)) }; }
    VECTOR(normal, 0x30);
    void setCorner(uint32_t i, uint32_t point) const { lift::Store<uint32_t>(base, at + 4 + i * 4, point); }
};
// A body's faces and points in the world
struct Shape : Object
{
    static constexpr uint32_t kSize = 0xC10;
    FIELD(uint32_t, faces, 0x0);
    FIELD(uint32_t, points, 0x4);
    Face face(uint32_t i) const { return Face{ { base, at + 0x10 + i * 0x40 } }; }
    uint32_t pointAt(uint32_t i) const { return at + 0x810 + i * 0x20; }
    Vector point(uint32_t i) const { return { lift::LoadV(base, pointAt(i)) }; }
    void setPoint(uint32_t i, Vector v) const { lift::StoreV(base, pointAt(i), v.v); }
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
// Calls one of a body's own functions (a virtual): cars, walls and cones each react in their own way
struct Virtual
{
    enum : uint32_t { Asleep = 0x0, WakeUp = 0x4, TellsWorld = 0x8, Friction = 0x10, Move = 0x14, ScaleTorque = 0x18, ScaleWallTorque = 0x1C, MeetTrack = 0x20, MeetTriangles = 0x24, Hit = 0x2C };
};
uint32_t Call(Body body, uint32_t which);
void TakePush(Body body, Push push, bool asIs, float damageScale);
Vector Own(Body body, Vector v); // a vector of the world along a body's own axes
bool BoxesOverlap(uint8_t* base, uint32_t a, uint32_t b);      // touch.cpp; each a centre, three axes and half its size
bool Collide(Body a, Body b, float dt);                    // impact.cpp: hits them against each other if they touch
bool FindTouch(Body a, Body b, Touch touch, float dt); // where they touch, if they do
} // namespace physics
