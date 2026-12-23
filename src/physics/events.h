// What the physics tells the rest of the game: notes in a queue of the world's, for the sounds and whoever else listens.
#pragma once

#include "physics/car.h"

namespace physics
{
struct Event // the game's kinds of CPhysicsEventBase
{
    enum : uint32_t { Collision, GearShift, OpenBlowOffValve, WakeUp, GoToSleep };
};
void TellGearShift(Car car, uint32_t wanted, uint32_t gear, uint32_t mode); // mode: ClutchMode::Opening or Closing
void TellBlowOff(Car car, uint32_t frame, float loud);                      // the turbo's, loud 0-1
void TellCollision(uint8_t* base, uint32_t world, uint32_t event);           // an event with all but its kind filled in
inline thread_local bool t_testing = false; // a car on the proving ground (proving.cpp): nobody is to hear of it
} // namespace physics
