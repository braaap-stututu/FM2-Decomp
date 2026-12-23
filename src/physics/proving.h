// A proving ground: tests on the race's own cars, on flat tarmac, with any tuning and any parts (proving.cpp). It does
// nothing unless FM2_PROVING names a file of tests.
#pragma once

#include "physics/car_data.h"
#include "physics/world.h"

namespace physics
{
namespace proving
{
void Note(Car car, CarData data); // a car being set up: what from
void Run(World world);            // once, well into the race
}
void RefitCar(Car car, CarData data); // setup.cpp
void MakeAsNew(Car car);              // placing.cpp
void StepCar(Car car, float dt);      // step.cpp
} // namespace physics
