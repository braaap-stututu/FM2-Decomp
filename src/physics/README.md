# FM2's handling model, readable

This is how a car drives in Forza Motorsport 2, written out as ordinary C++ with named parts. It isn't a remake or a
guess: every function here is compared with the game's own code, bit for bit, while the game runs.

- Want to know **what it means for driving**? Read [docs/handling-guide.md](../../docs/handling-guide.md) instead.
- Want the **model on one page**? See the top of [docs/physics-model.md](../../docs/physics-model.md).

## Where to start

Read `step.cpp` from the bottom up. `frame::Step` is one frame of one car, and it calls everything else in order:

1. **Once a frame** (`gearbox.cpp`, `before_frame`): the driver's controls, fuel, the gears, the tyres' heat and grip.
2. **Then 239 times a second**, so four times a frame at 60 fps:

   | Step | What happens | File |
   |---|---|---|
   | `before_substep` | rev limiter, misfires, nitrous, rollover help | `controls.cpp` |
   | | ABS, traction and stability control | `assists.cpp` |
   | `forces` | gravity, holding a parked car, and everything below added up | `forces.cpp` |
   | | drag, downforce, wings | `aero.cpp` |
   | | springs, dampers, bump stops | `suspension.cpp` |
   | | the tyres | `tyre_force.cpp` |
   | `steering` | the front wheels' angle | `steering.cpp` |
   | `drivetrain` | engine, clutch, differentials, brakes, wheel spin | `drivetrain.cpp` |
   | `integrate` | the car moves; what follows from that | `state.cpp` |
   | `contact` | each wheel finds the ground again | `contact.cpp`, `ground.cpp` |
   | `slow` | turbo, gusts, juddering tyres, brake heat | `step.cpp`, `chance.cpp` |

3. **At the end of the frame** a racing wheel's force feedback (`force_feedback.cpp`).
4. **Once for all cars**, before they are stepped: the slipstream (`drafting.cpp`).

All of that is one car. `world.cpp` is a frame of everything: the cars, then things that were knocked over, then every pair
that can meet, then the track.

| Collisions | File |
|---|---|
| where two bodies touch, and which way out is | `touch.cpp` |
| bounce, friction, the news of it | `impact.cpp` |
| walls, tyre walls, rumble strips | `walls.cpp` |
| what breaks | `damage.cpp` |

## How to read a function

```cpp
IF (engine.speed > car.limiterSpeed)      // IF is an ordinary if. The check notes which sides ran
{
    engine.cutTime = 0.0f;                // reads and writes the game's own memory, like any member
    engine.limiting = 1;
}
```

| You see | It means |
|---|---|
| `car.steerMost` | a field of the game's own structure. `car.h` lists them by topic, with the unit and, in `[brackets]`, the game's own name |
| `settings.TractionControlSpeed` | a setting from the game's files, under its official name (`settings.h`) |
| `Ramp(x, x0, y0, x1, y1)` | a straight line from (x0, y0) to (x1, y1), flat outside it. The game uses this everywhere |
| `Clamp`, `AtMost`, `AtLeast` | hold a value within limits |
| `Lower(a, b)`, `Higher(a, b)` | the smaller and larger of two limits. The game sorts its limits before using them |
| `Select(test, a, b)` | `a` if `test` is 0 or more, else `b` |
| `MulAdd(a, b, c)` | `a * b + c`, rounded once. `MulSub` is `a * b - c`, `SubMul(c, a, b)` is `c - a * b` |
| `!(a < b)` instead of `a >= b` | deliberate: the two differ when a number is invalid, and the game does it this way |
| `perMass`, `perRadius` | 1 / mass, 1 / radius |
| `...Mean` | the average of the last four substeps |
| `...Share` | a fraction, mostly 0 to 1. A slip share of 1 is where the tyre grips best |
| `StackFrame frame(...)` | bookkeeping for the check. Skip it |
| `CallGame(...)` | a service of the game's, such as memory (`events.cpp`). No physics is left in there |
| `PHYSICS_MODEL(82662E48, ...)` | ties the function above it to the game's function at that address. Skip it |

**Units:** metres, seconds and radians. **Mass is in 100 kg, force in 100 N** and torque in 100 Nm, so they work together
without factors. Temperatures are in °F, pressures in psi.

**Axes:** right, up, forward. Wheels 0 and 1 are in front, 2 and 3 behind.

**Odd-looking sums** are often there on purpose. `(a + b) + c` and `a + (b + c)` can round differently, and these follow
the game to the last bit. Don't simplify them without checking.

## Setting a car up

This happens once, when a car is made or its tuning changes. It turns what the database says of the car, its upgrades and its
tuning into the fields above. Start at the end of `setup.cpp`; [docs/tuning-guide.md](../../docs/tuning-guide.md) says it in
plain words.

| What | File |
|---|---|
| What the database says, with its own column names and units | `car_data.h` |
| Each tuning slider as a place in its range | `tuning.cpp` |
| Weight, inertia, size and collision spheres | `setup_body.cpp` |
| Torque curves, boosts, redline, launch | `setup_engine.cpp` |
| Wheels, arms, springs, dampers, alignment | `setup_wheels.cpp` |
| The tyres' grip tables and curves | `tyre_tables.cpp` |
| Steering, gears, differentials, bars, assists, wings, brakes, shift points | `setup.cpp` |

## The files

| | |
|---|---|
| `car.h` | the car, its wheels, engine and tyres: the best overview of what the model knows |
| `settings.h` | every physics setting |
| `mathf.h`, `rotation.h` | the arithmetic, tables, vectors and rotations |
| `tyre_table.h`, `tyre_tables.cpp`, `tyre_heat.cpp` | grip curves; temperature, pressure and wear |
| `solve.h`, `solve.cpp` | four equations at once (four-wheel drive), tangents |
| `events.h`, `events.cpp` | what the car tells the rest of the game, such as a gear change |
| `geometry.cpp` | where each wheel is and how it leans |
| `performance.h`, `performance.cpp` | how hard a car can brake, corner and accelerate, as the game itself works it out |
| `track.cpp` | the track's triangles near a box, and the ground at a point |
| `placing.cpp` | a car made as new, put down on the track, and saved and brought back whole |
| `shapes.cpp` | the shapes bodies collide with: a car is a box with its corners cut |
| `ai.h`, `ai_skill.cpp`, `ai_speed.cpp` | the AI drivers: how hard they drive, and the speed they plan ([docs/ai-guide.md](../../docs/ai-guide.md)) |
| `proving.cpp` | a test track inside the game: any setting on any car, driven by a machine |
| `guest.h`, `guest.cpp` | how fields reach the game's memory, and the check's bookkeeping |

## Changing and checking it

- **Playing on it:** `-DFM2_PHYSICS_MODEL=ON -DFM2_LIFTED=OFF -DFM2_STORE_LOG=OFF` (build/deck-tu-readable). Races there
  are as fast as, and no different from, the game's own.
- **Checking it:** the same with `-DFM2_STORE_LOG=ON` (build/deck-tu-model), then
  `FM2_CHECK_EXE=build/deck-tu-model/fm2.exe tools/decomp/deck/routes.sh check _m <route>`. `check_*.tsv` has a row a
  function: calls compared, calls that differed, and which branches ran.
- `tools/decomp/ranges.py <fm2.log>...` lists the sides of conditions, clamps and ramps that no compared call took.
  Agreement says nothing about those.
- `FM2_LIFT_FUZZ=<n>` also compares n altered states a check, and `FM2_LIFT_FUZZ_FROM` starts those from states no route
  has, such as a racing wheel (both explained in `src/decomp/lift.cpp`).
- `tools/decomp/readable_cov.py` tells how much of the game's physics code this covers, and the largest functions it leaves.
- **Renamed something or changed a comment?** Compare the compiled code before and after: if it is the same, nothing changed.

**Not here:** reading the database, loading the track, and passing events on to the rest of the game.
