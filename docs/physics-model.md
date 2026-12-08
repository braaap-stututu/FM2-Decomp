# FM2 physics/handling model: what is known

The goal (the user, 8 Dec 2026): extract FM2's physics/handling model, the hardest part to recreate. This file
collects what the decomp has established about it: the objects, their fields, where the data comes from, and the order
of the step. Addresses are TU4. "Seen" means read from a running race (`tools/decomp/deck/handtrace.py`);
"code" means read from the lifted/decompiled functions. Coverage counts: `tools/decomp/physics_cov.py`.

## Classes

| Class | What | Named functions |
|---|---|---|
| `CCarDynamics` | a car's rigid body and everything on it | 229 virtuals (138 ran in a race) |
| `CPhysicsWorld` | the world the cars step in | 21 |
| `CTireModel` | tyre forces | 5 |
| `CBrakePartModel`, `CSpringDamper`, `CBaseCarModel`, `CCarModel`, `CPhysics`, `CForzaPhysics` | parts, setup | few |
| `CCar` (vtable 8200311C) | the game object; holds no moving state | 10 |

Live car dynamics objects are `TRefCountedObject<CCarDynamics>`, vtable **82122370** at +0 (one per car: 8 in race=0);
the `CCarDynamics` part (vtable 82122DC0) and the `ICarDynamics` interface (8212298C, at +0x4E0, hence the `@4E0`
in the virtuals' names) follow.

## The rigid body (TRefCountedObject<CCarDynamics>, seen 7-8 Dec)

| Offset | Field | Example (race=0, car 0) | How it was told |
|---|---|---|---|
| +0x000 | vtable 82122370 | | |
| +0x010 | position x y z (w = NaN) | 577.4 6.16 -921.1 | moves at the velocity |
| +0x020 | orientation, 3x3 rotation matrix, rows at +0x20, +0x30, +0x40 (16-byte stride) | | orthonormal |
| +0x050 | linear velocity x y z (m/s) | 49.46 0.23 28.08 | position's rate of change |
| +0x060 | angular velocity x y z (rad/s) | 0.013 -0.076 -0.001 | small, changes with yaw |
| +0x070 | (changes; acceleration or force? y about -1.8) | 0.150 -1.770 -0.160 | |
| +0x080 | world inertia tensor (3x3 symmetric, rows +0x80/+0x90/+0xA0) | diag 8.216 23.175 16.722 | trace = body trace |
| +0x0B0 | world inverse inertia (3x3, rows +0xB0/+0xC0/+0xD0) | diag 0.195 0.043 0.096 | |
| +0x0E0 | mass (units of 100 kg?) | 11.499 | constant |
| +0x0E4 | inverse mass | 0.087 | = 1/11.499 |
| +0x0F0 | body inertia, diagonal 3x4 (+0xF0, +0x104, +0x118) | 20.566 23.417 4.130 | constant; sum 48.11 = world trace |
| +0x0FC, +0x10C, +0x11C | (constants 0.602, 3.121, 300.59) | | |
| +0x120 | body inverse inertia diagonal (+0x120, +0x134, ...) | 0.049 0.043 | = 1/20.566, 1/23.417 |
| +0xEA0 | a second copy of position/orientation/velocity (previous step?) | | follows +0x10 |
| +0xEC0..+0xED0 | 4-5 values moving together, -2..-16 | | (wheels? not known) |
| +0xF14 | a clock (1.0/s) | | |
| +0xF38 | race clock (s) | 58.6 | 1.0/s, starts at the race start |

## Data the model reads (code, 7 Dec)

`gamedb.slt` tables are loaded into the car data struct by 28 loaders (`tools/decomp/physfields.py` ->
`out/decomp/physfields.tsv`, 267 fields); the car data builder 825B5558 places them: weight +1184, body aero +1216,
front/rear wing aero +1392/+1472, brakes +1552, differential +2056; springs, anti-roll bars and tyres go to another
struct (not mapped yet). Readers: `tools/decomp/physreaders.py`.

## The step

Not established yet. Next: `FM2_CALLTRACE_AT` (coverage build) records every call for a window of a race, in order
with its thread: the physics thread's sequence over a few ticks.

## Coverage (8 Dec)

Physics tree (roots: the classes above, now including `CCarDynamics` and `CCarPartCollObj`): 1,380 functions, 1,028
ran in the routes, **613 kept** (verified lifted code in the kept build `out/lift-kept74p`).
