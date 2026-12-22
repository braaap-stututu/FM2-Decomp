# FM2's handling model, readable

The game's physics functions rewritten as ordinary C++ with named fields, from the asm and the lifted code. Each runs
under the same check as the lifted functions (`src/decomp/lift.h`): in the check build every call is compared with the
game's own code, bit for bit, so what's here is known to be what the game does on the calls that happened.

- `guest.h`: fields of the game's structures (big-endian guest memory) as plain-looking members.
- `mathf.h`: the PowerPC float operations that matter for exact results, and the game's small table and ramp helpers.
- `rotation.h`: 3x3 matrices as values (`Axes`), rotations, inertia in world axes. `ground.h`: triangles, surfaces, bumps.
- `car.h`: the structures: `Car`, `Wheel`, `TyreData`; the game's own names stand in brackets. `settings.h`: the physics
  settings, under the names the game loads them by.
- `step.cpp`: a frame of one car, the place to start reading; `forces.cpp`: everything that pushes on it.
- one `.cpp` per part of the model, each function registered with `PHYSICS_MODEL`.

`IF (condition)` is an `if` whose two sides the check counts, so a function's row in `check_*.tsv` says which branches
were ever compared. Build and run: `-DFM2_PHYSICS_MODEL=ON -DFM2_STORE_LOG=ON -DFM2_LIFTED=OFF` (build/deck-tu-model),
then `FM2_CHECK_EXE=build/deck-tu-model/fm2.exe tools/decomp/deck/routes.sh check _m <route>`.
`tools/decomp/ranges.py <fm2.log>...` lists the sides of conditions, clamps and ramps that no checked call took: agreement
says nothing about those. `FM2_LIFT_FUZZ=<n>` also compares n altered states a check, and `FM2_LIFT_FUZZ_FROM` gives states
to start those from that no route has, such as a racing wheel (both explained in `src/decomp/lift.cpp`).

To play on it: the same with `-DFM2_STORE_LOG=OFF` and no check variables (build/deck-tu-readable). Races there are as fast as,
and no different from, the game's own.

Units: metres, seconds, mass in 100 kg, force in 100 N, temperatures in Fahrenheit, pressures in psi.
