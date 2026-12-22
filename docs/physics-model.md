# FM2 physics/handling model: what is known

**Corrections, 22 Dec (from writing the model out in `src/physics/`; the older text below is wrong on these):**
- `8266AA18` is the **drivetrain** (wheel and engine accelerations through the differential), not the integration. The
  integration is `82662E48`: semi-implicit Euler; rotation is kept as **angular momentum, car+0x70**, and the car never
  turns faster than 6 rad/s. `8265D198` copies the state out of the car, `8266A090` puts it back.
- wheel+0x4 is the wheel's **rotation angle** (-pi to pi), not the suspension's speed; wheel+0x33C and tyre+0xB64 are
  moments of inertia, wheel+0x340 / +0x344 the brake and hand brake strength in g.
- The virtual at +0x358 gives the **velocity of a point of the car** (v + omega x r). `82665D18` uses it for the damper;
  its cosine is between the ground's normal and the car's up axis.
- **Gravity isn't constant** (`8266A7D0`): it is scaled up by settings (82A1C934; C93C for each wheel off the ground;
  C938 with none on it).
- **What the assists and the tyre heat read is the mean slip of the last four substeps** (wheel+0x1F0, +0x208, +0x220;
  `82662A60`), in shares of the slip the tyre peaks at, not the slip of the moment.
- **Two grip factors don't turn the car** (`826688D0`): the torque is of the tyre's force divided again by wheel+0x44 and
  by the compound's drive/brake grip (wheel+0x50) or side grip (tyre+0xC). Raising those pushes the car harder without
  rolling or yawing it more; the grip from heat, wear, camber and the surface does both.
- **The tyres' yaw torque is limited** (`8265E918`) between 10 and 20 m/s and up: a factor and a limit of the car's own,
  one pair when the torque adds to the rotation, another when it goes against it. Below, the limit is ten times higher.
- **Surfaces drag** (`826688D0`): a rolling resistance per surface, by speed, on a load halfway between the wheel's own
  and a quarter of the car.
- **A parked car is held** (`82665690`): tyre forces need slip, so under 2 m/s with four wheels down and no throttle a
  separate force stops the car within the step, as far as grip allows.
- **Downforce can pass the springs by** (`8265EDB8`): where the springs carry a set share of the car's weight, the rest
  goes to the tyres directly. The game's sum for the rear wheels counts the rear wing twice and leaves the body's rear
  downforce out (it looks like a slip in the original).
- **Substeps:** a setting (82A1CA04) a 1/60 s, more in a longer frame, and no frame counts for more than 0.1 s.
- car+0x11C8 is the **automatic clutch's state** (1 launching, 3 opening, 6 closing), not a traction control mode.
- Slow wheels are up to four times heavier to turn (not the engine) (`826617E0` and `8266AA18`), to keep them steady.

The goal (the user, 8 Dec 2026): extract FM2's physics/handling model, the hardest part to recreate. This file
collects what the decomp has established about it: the objects, their fields, where the data comes from, and the order
of the step. Addresses are TU4. "Seen" means read from a running race (`tools/decomp/deck/handtrace.py`);
"code" means read from the lifted/decompiled functions. Coverage counts: `tools/decomp/physics_cov.py`.

## The model in one page (9 Dec)

Each car is a rigid body (`TRefCountedObject<CCarDynamics>`, vtable 82122370) on four wheels (structs inside it at
+0x11D0, 0x3C0 apart). The cars are stepped on the main game thread, inside the frame, **6 substeps per car per frame
(360 Hz at 60 fps)**. A substep, top down (`82673CB0` the car step -> `8266B7C0` -> `8266B6D8`):
1. setup (`8266A090`), then per wheel the **ground contact** (`82668870` -> `82665208`: a ray/triangle query into the
   world's collision, the contact point, frame and ground triangle kept in the wheel);
2. car-wide work (`82668280`/`82663170`: drivetrain? engine speed at +0x624 is read by `8265F948`, the engine torque);
3. per wheel the **suspension force** (`82665D18`): spring = rate x compression, damper (bump/rebound), anti-roll bar
   terms, bump stop, clamps; force along the suspension axis and its torque on the body; the result is the wheel load;
4. per wheel the **tyre force** (`826660C8`): load and slip velocities in, a combined-slip (friction-circle) square
   root, a longitudinal and a lateral force out, divided by the car's mass;
5. **integration** (`8266AA18` -> `826617E0` x4, `8265F948`): the forces and torques into velocity, angular velocity,
   position and orientation; wheel spin (rad/s).

The data: `gamedb.slt` tables loaded by 28 loaders; the suspension rows (`List_SpringDamperPhysics`) are per unit of
mass and multiplied by the car's `CurbWeight` (units of 100 kg) into the wheel's rates. Units: metres, seconds, mass in
100 kg, so forces in 100 N.

Verified so far (12 Dec, round 104, where the work paused): **179 of the substep's 235 functions** (211 lifted), the trig helpers among them are lifted code that agreed with the
original on every checked call and are kept in the build: the tyre force, the integration and the setup among them;
not yet the suspension force (`82665D18`: differs on 1.8% of calls) or the ground contact (`82665208`: on nearly all).
Since then (21 Dec, round 109): **199 of 235**, the suspension force and the aerodynamics among them; the ground contact
and the whole substep (`8266B7C0`) agree with the original on 16,384 of 16,384 traced calls each.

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

More car fields (code + the 8 Dec dump):
- +0xD50..+0xD5C: four wheel pointers (= car+0x11D0, +0x1590, +0x1950, +0x1D10); `8266AA18` (integration, kept) turns
  them back into indices with `(p - car - 0x11D0) / 0x3C0`, which confirms the wheel layout from the code side.
- +0x624: engine angular velocity, rad/s (646 -> 650 in 0.5 s; about 6,200 rpm), read by `8265F948` (engine torque
  from it through `8265F878` and the virtual at slot 0x414; rev-limit and boost-like interpolations: +0xBD8..+0xC10).
- +0xC74: 3.5 (S4) / 2.697 (RL): the current gear ratio? (`8266AA18` reads it when the byte +0xC80 is set, else an
  entry of the array at +0xC64).
- +0xD48: 1.0 (a scale `8266AA18` multiplies +0xCE8/+0xCEC by).

## The wheels (seen 8 Dec, race=0: car 0 = Audi S4 '00, Data_Car Id 429; car 1 = Acura RL A-Spec '06, Id 418)

Four wheel structs inside the car dynamics object: **wheel i at car + 0x11D0 + i x 0x3C0** (960 bytes each), found
as the period at which 38 constant words repeat four times, placed by the suspension code's fields (`wheel+0xA0` a
contact point near the car, `wheel+0xD0` a unit vector, the contact flag `wheel+0x2EC` = 1 on all four). Wheels 0-1
front, 2-3 rear. The cars told apart by the mass `car+0xE0` = `Data_Car.CurbWeight` (units of 100 kg: 15.35 the S4,
18.00 the RL) and the front weight (S4: CG 1.07 m behind the front axle and 1.539 m ahead of the rear, 0.59 front =
`FrontWeight-pct` 0.59).

**The suspension rows are per unit of mass: the game multiplies them by `CurbWeight`.** The S4's stock rows in
`List_SpringDamperPhysics` (Ordinal 429: 919 front, 922 rear) times 15.35 give the wheel fields exactly:

| Wheel field (float index, offset) | Front | Rear | gamedb (x CurbWeight unless noted) |
|---|---|---|---|
| [0xC3] +0x30C spring rate | 840.9 | 584.4 | `DefSpringRate` 54.784 / 38.070 |
| [0xC4] +0x310 bump damping | 41.14 | 28.59 | `DefDampenBumpRate` 2.6801 / 1.8624 |
| [0xC6] +0x318 rebound damping | 82.28 | 57.18 | `DefDampenReboundRate` 5.3602 / 3.7248 |
| [0xC5] +0x314, [0xC7] +0x31C damper force clamps | 460.5 | 460.5 | `DampenBumpClamp`, `DampenReboundClamp` 30 |
| [0xC9] +0x324 bump stop rate | 1842 | 1842 | `BumpstopStiffness` 120 |
| [0xCA] +0x328 bump stop damping | 46.05 | 46.05 | `BumpstopDamping` 3 |
| [0xC8] +0x320 | 122.8 | 122.8 | 8 x 15.35 (which column: open) |
| [0xD2] +0x348 / [0xD3] +0x34C | 120 / 30 | same | `BumpstopStiffness` / `DampenBumpClamp` (as is) |
| [0xCE] +0x338 | 2 | 2 | `YMaxSpringVel` 2.0 (as is) |
| [0xD8], [0xD9] +0x360 | 0.125 | 0.125 | `CamberChangeRatioCompression/Expansion` (as is) |
| [0xE1]/[0xE2] +0x384 | 0.9962 / -0.0872 | 0 | cos/sin of `Caster` 5 deg (front) |
| [0xE4] +0x390 | +/-0.1 | 0 | `SteerRotAxisTireOffsetX` 0.1 |
| [0xC0] +0x300 / [0xC1] +0x304 | 0.3171 / 3.153 | same | wheel radius (m) / its inverse |
| [0xCB] +0x32C | -0.1933 | -0.1933 | the spring's reference length |
| [0xDB] +0x36C | -/+0.0087 | 0 | front toe (0.5 deg) |
| [0xE8] +0x3A0 | -/+0.755 | +/-0.753 | wheel position from the CG, lateral |
| [0xE9] +0x3A4 | -0.1405 | -0.1405 | vertical |
| [0xEA] +0x3A8 | 1.07 | -1.539 | longitudinal (2.609 between axles; `Wheelbase-m` 2.707) |
| [0xD0] +0x340 / [0xD1] +0x344 | 3.882 / 0 | 1.402 / 2.051 | (brake / drive?) |

(Checked exactly on a second car too, the McLaren F1 GTR (rows 1245/1246 x 11.0: springs 656.35 / 984.52, bump
38 / 57, rebound 76 / 114, clamps 330, bump stop 1320 / 33). The same rule holds on the RL: spring / static wheel mass equal on all four wheels, damping ratios 0.25 / 0.5; the
S4's are 0.333 / 0.667. Ride frequencies 2.17 and 2.12 Hz: the rows were designed per frequency and damping ratio.)

### The wheel's moving state (the same dump, 0.5 s apart, the S4 at 61.4 m/s)

| Field | Values (wheel 0-3) | Meaning |
|---|---|---|
| [0x0] +0x000 / [0x1] +0x004 | -0.14 / -1.8..2.1 | suspension position / velocity (the spring and damper inputs) |
| [0x2] +0x008 | 195 | **wheel spin, rad/s** (195 x radius 0.317 = 61.8 m/s, the car's speed) |
| [0xB]..[0xD] +0x02C | 144-152 | three per tyre, slowly rising: inner/middle/outer tyre temperature (F?) |
| [0xF] +0x03C | 31 | tyre pressure (psi?) |
| [0x12], [0x13] +0x048 | 0.998-1.0 | (wear / grip factors?) |
| [0x1F] +0x07C | -1.9 -7.5 +1.9 +7.5 | mirrored left/right (a lateral term) |
| [0x20] +0x080 | 0.88-1.48 | written by the tyre force 826660C8 (a load ratio) |
| [0x24] +0x090 | the car's up vector | suspension axis |
| [0x28] +0x0A0, [0x2C] +0x0B0 | world point | the contact point (and its previous?) |
| +0x0C0..+0x118 | unit vectors | the contact frame |
| +0x140, +0x160, +0x180 | world points | the ground triangle under the wheel (three vertices) |
| [0x6D] +0x1B4 | 47-74 | (load including aero?) |
| [0x6F]..[0x9E] | 8 groups of 6 | **a per-substep history** (6 slots = the 6 substeps of a frame) of 8 tyre quantities: [0x6F] ~5.8 = **the tyre force's first output** (`826660C8` stores `*r9` at wheel+0x1BC: the longitudinal force; about equal on all four wheels of the four-wheel-drive S4 at a steady speed), [0x75] -4..-21 (the lateral force: grows in the corner), [0x7B] 0.03-0.05, [0x81] -0.03..-0.12, [0x87] 0.05-0.12 (slip angle / ratio?), [0x8D], [0x93], [0x99] = the suspension force |
| [0x99] +0x264 | 44 49 38 33 | **the suspension force = the wheel's load** (written by 82665D18; mean 37.6 = 15.35 x 9.8 / 4) |
| [0xA2] +0x288 | 0.22-1.0 | |
| [0xA3] +0x28C | 61.4-61.5 | **ground speed at the contact**, m/s |
| [0xA5] +0x294, [0xA6] +0x298 | +/-0.40 +/-0.59, +/-0.30 | mirrored left/right: **anti-roll bar** terms (82665D18 adds them to the spring force) |
| [0xA8] +0x2A0 | 44 48 36 33 | **the spring force** (written by 82665D18) |

### Other per-car tables (gamedb, keyed by the car's Ordinal; checked against the S4, 9 Dec)

`List_UpgradeWeight` (`Mass` 1534.98 kg: `CurbWeight` 15.35 is it / 100, so the physics mass unit is 100 kg;
`CMHeight` 0.3, `CMBackFront` 0.59 = the measured front weight, `CMLeftRight` 0.5, then 2.0328 / 0.9453 / 4.7072: not
the body inertia / mass, 1.92 / 2.19 / 0.42, directly), `List_UpgradeTransmission` (`FinalDriveRatio` 4.111, gears
reverse -3.455, 1st **3.5 = car+0xC74**, 1.889, 1.231, 0.967, 0.806, 0.684; `MomentInertia`, `GearShiftTime`),
`List_UpgradeDifferential` (front/rear/centre limited-slip torques), `List_UpgradeClutch` (`ClutchMaxTorque`, in/out
times), `List_UpgradeDriveline` (`MomentInertia`), `List_UpgradeBrakes`, `List_UpgradeEngine*` (torque/inertia scales,
`RedlineRPM`), `List_UpgradeSpringDamper` / `List_UpgradeAntiSway` (-> `List_SpringDamperPhysics` rows),
`List_UpgradeFrontBumper` / `RearWing` (-> `List_AeroPhysics`: `Drag0`, `Downforce0`, `Drag1`, `Downforce1`,
`AngleZeroDownforce`, `LateralDrag`), `List_UpgradeRearBumper` (`BodyAeroForwardDownforceFront/Rear`),
`List_UpgradeTireCompound`, `List_UpgradeTireWidth`, `List_UpgradeRimSize`. car+0xC6C = 802.1 (the engine's top
speed in rad/s, 7,660 rpm?).

**The aerodynamics: `8265EDB8`** (17 KB, lifted 9 Dec with the new call overrides) reads the body's orientation,
velocity and mass, each wheel's +0x284, and the **aero block at car+0x1030..+0x1120**: the body's and both wings'
drag and downforce coefficients. **The gamedb values are kilograms of force at 150 mph** (the McLaren's body downforce
150 + 150, front wing 90 and rear wing 210 add up to its `TotalDownforce@150mph-kg` 600), and each coefficient is

    coefficient = value x g / (100 x (150 mph)^2) = value x 9.80665 / (100 x 67.056^2) = value x 2.180948e-5

so that the force is coefficient x v^2 (v in m/s) in the physics' force unit, 100 N (mass in 100 kg). Checked to 7
digits on all 16 coefficients of the S4 (`wheeldump`) and the McLaren F1 GTR (`aerodump`, the `aerowing` route):

| Field | Meaning | gamedb |
|---|---|---|
| +0x10B0 / +0x10B4 | body drag, longitudinal / vertical | `Data_Car.BodyAeroLongitudinalDrag` / `BodyAeroVerticalDrag` |
| +0x10B8 / +0x10BC | body drag, lateral front / rear | `BodyAeroLateralDragFront` / `Rear` |
| **+0x10C0 / +0x10C4** | **body downforce front / rear** | `BodyAeroForwardDownforceFront` / `Rear` |
| +0x10C8, +0x10EC, +0x111C | cos 45 deg | `BodyAeroAngleZeroDownforce` / the wings' `AngleZeroDownforce` |
| +0x10CC | wind instability scale (as is) | `BodyAeroWIForceScale` |
| +0x10D8 / +0x1108 | where the front / rear forces act: the axles from the CG | |
| +0x10E0 / +0x10E4 / **+0x10E8** | front aero part: drag / lateral drag / **downforce** | `List_AeroPhysics` (front bumper's `AeroPhysicsID`): `Drag0..Drag1`, `LateralDrag`, `Downforce0..Downforce1` at the tune slider |
| +0x1110 / +0x1114 / **+0x1118** | rear wing: drag / lateral drag / **downforce** | the rear wing's `List_AeroPhysics` row, the same way |
| +0x106C / +0x1070 | changing (86 -> 85.7, 48 -> 47.7 at 81 m/s): the current aero forces? | |

The wing values are the rows interpolated at `DefaultTuneSlider` 0.5 (race-now cars are untuned): (Drag0 + Drag1) /
2, (Downforce0 + Downforce1) / 2. The S4 has no wings or body downforce (zeros). (A first reading on 9 Dec divided by
the mass and saw a 0.7166 factor on the McLaren: that was 11.0 / 15.35, the two cars' masses; there is no mass in it.)

## Data the model reads (code, 7 Dec)

`gamedb.slt` tables are loaded into the car data struct by 28 loaders (`tools/decomp/physfields.py` ->
`out/decomp/physfields.tsv`, 267 fields); the car data builder 825B5558 places them: weight +1184, body aero +1216,
front/rear wing aero +1392/+1472, brakes +1552, differential +2056; springs, anti-roll bars and tyres go to another
struct (not mapped yet). Readers: `tools/decomp/physreaders.py`.

## The step (call trace, 8 Dec)

`FM2_CALLTRACE_AT=75000 FM2_CALLTRACE_MS=40` on the coverage build in race=0 (980k calls in 40 ms) ->
`tools/decomp/calltrace.py out/calltrace_race.tsv <kept list>`. The cars are stepped **on the main game thread** (the
one running Lua; the render thread 440 calls none of it), inside the frame, in a burst of ~9,000 calls: one **substep
per car** starts at `CCarDynamics::vf261`, 49 of them in one frame (8 cars x 6 substeps: 360 Hz at 60 fps).
A substep (the most complete shape, 274 calls; others skip parts):

1. `vf261` start: `8265F878`, `826698B0` x4, matrix helpers (`825731C0`, `82743268`, `82572A60` x4), `8266A090`,
   `82668230`, `826752B8`
2. `vf265`, then **4 times** (a wheel each): `82665208`, `82672898`/`826757A8`/`825759E0` (the world's collision
   code, 8267xxxx): the wheels' ground contact
3. `vf266`, then **4 times**: `8265DC68` and 3x3 matrix/vector work: each wheel's frame / suspension geometry
4. ~25 one-off calls `82662A60` ... `8266A7D0` (car-wide: drivetrain, engine, differential?)
5. `vf207` x2, then per wheel `vf212`/`vf214` blocks and **4 times** `82665D18` ... `82660800`: the wheel forces:
   `82665D18` is the suspension (below); the tyre forces are not identified yet (`8265EDB8`, `82669840`?); the
   `CTireModel` virtuals are not on this path
6. `vf207`: `82669840`, `8266AA18`, `826617E0` x4, `8265F948`: integration / write-back

### Who calls what (static calls, 8 Dec)

`CCarDynamics::vf261` is only a getter (a byte at +0xCE0 times a constant) called first in each substep; the substep is
the static call tree below (status on 8 Dec: K kept, d differs, n not lifted, u lifted and not yet checked):

```
82673CB0  n  the car step: reads the rear downforce (physreaders.py); more than 64 branches; calls the substep
  82669B08  n
  8266B7C0  d  one substep (also called by CCarDynamics::vf245 / vf246)
    82668280  K  -> 82663170 K                                      car-wide
    8266B6D8  d
      82662E48  n  piece of a float between sizes
      8266A090  K  -> 82668230 K -> 826752B8, 826669B0                setup
      82668870  d  -> 82665208 n x4 (assignment to a piece)          wheel ground contact
      82662A60  K
      8266B560  d
        8266A7D0  d (stack) -> 8265EDB8 n (Ghidra restart warning), 82665D18 u   wheel forces
        82669840  d
        8266AA18  K -> 826698B0, 82666B38, 826617E0 K x4, 8265F948 K  integration / write-back
```

### The car-wide part: 82668280 (kept)

`82668280(car, ..., f1 = the substep's time step)`: unless the byte `car+0x3A1C` is set, `82663170` and `8265D270`;
then `8265D340`, `826633D0`; then a loop over the four wheels (from `car+0x11EC`) that normalises the car's velocity
(+0x50) with the hardware's reciprocal square root estimate (`vrsqrtefp`: the lifted code reproduces the estimate, the
function is kept). `82663170` (kept) is a state machine on a value from the `ICarDynamics` virtual at slot 0x414 (the
one the engine torque `8265F948` calls): below a threshold, with two flags clear, it sets `car[0x194]` and fires an
event through `82674DE0` (a stall / launch? control logic rather than force).

### The suspension force: 82665D18 (code, 8 Dec)

`82665D18(car r3, float force[4] r4, float torque[4] r5, wheel r6, r7, v127)`, once per wheel per substep:
- clears the force, the torque and two wheel outputs (`wheel[0xA8]`, `wheel[0x99]`);
- only for a wheel with ground contact (`*(char *)(wheel + 0xBB*4)`), asks the world for the contact (the car's
  `ICarDynamics` at +0x4E0, virtual slot 0x358, vector arguments: the contact point and direction, `wheel+0xA0`,
  `wheel+0xD0`) -> a contact frame;
- compression = dot(suspension axis `wheel+0x90`, the contact normal); **spring** = `(wheel[0] - wheel[0xCB]) *
  compression * wheel[0xC3]` (stored in `wheel[0xA8]`), **damper** terms `wheel[0xA5]`, `wheel[0xA6]`, a **bump stop**
  above `wheel[0xA7]` (`wheel[0xC9]`, `wheel[0xCA]`); the total clamped to [-`wheel[199]`, `wheel[0xC5]`], scaled by
  `wheel[0x18]`, and capped by the car's mass (`car+0xE0`) times a constant (82122E34); stored in `wheel[0x99]`;
- **force** = that times the axis (`*r4`), **torque** = the arm cross the force (`*r5`, vpermwi/vnmsub: a cross product).
(Indices are float indices into the wheel struct: `wheel[0xC3]` is at +0x30C. Meanings are read from the code's
shape; the names are provisional until a field is matched to its gamedb column.)

### The tyre force: 826660C8 (verified lifted code, 21 Dec)

Lifted since lift-all57/59 (fused multiply-add and fsqrts rules) and **0 wrong of 101,391 checked calls** in round 108.
A reading of the code (field meanings provisional, from the code's shape):
- **Tyre data** at `*(wheel + 0x3B0)` holds two 2-D tables of rows of 0x66 floats (408 bytes): a **longitudinal**
  one at +0x384 (900) and a **lateral** one at +0x24. Each has a **load axis** (min/max at +0x384/+0x390 and
  +0x24/+0x30, step scale +0x398 / +0x38, row count +0x39C / +0x3C) and a **combined-slip axis** (+0x3A0..+0x3B0 and
  +0x40..+0x50: min, max, step, scale, count). The vertical load `f1` is clamped to the load axis and both tables are
  **interpolated linearly** between rows (and between columns along the slip axis).
- **Peak slips**: column 0xC of each table's rows is a load-dependent **peak slip** (peak slip ratio, longitudinal;
  peak slip angle, lateral), interpolated by load like the rest.
- **Slips**: the slip ratio `|f4| / max(|f2|, eps)` (stored at wheel+0x24C; `f2` the ground speed along the wheel,
  `f4` the speed difference) and the slip angle `atan2(|f3|, |f2|)` (8242D888) are each **normalised by their peak**
  (with a camber/temperature-like factor from `pfVar10[2]`, `pfVar10[4]`).
- **Friction circle**: combined slip `s = sqrt(sx^2 + sy^2)` (at least DAT_82001F6C); the longitudinal force
  `*r9 = Tlong(load, s) * (sx / s) * load * grip * sign` and the lateral `*r10 = Tlat(load, s) * (sy / s) * ...`, where
  `grip` comes from the wheel's surface/grip product (`wheel+0x54 * wheel+0x44 * *pfVar10`, `wheel+0x50 * wheel+0x4C`)
  and 82660800 (a load/grip term). The table values are also kept (wheel+0x78, +0x74) and the forces divided by the
  car's mass (car+0xE0) times a constant (wheel+0x70, +0x6C).
- An ABS/TCS-like branch (car+0xFDC set, driven wheels only) limits the slip ratio above 1 and feeds the excess back
  into wheel+8 (the wheel's spin?).

### The tyre force (candidate): 826660C8 (code, 8 Dec)

`826660C8(car r3, wheel r4, ..., float *r9, float *r10, f1, f2, f3, f4)`, once per wheel per substep (in the wheel
force block, after `82660940`): `f1` load-like (clamped from below), `f2`-`f4` velocity-like (their absolute values
taken); a square root of a combined term (a friction circle / combined slip); writes two forces to `*r9` and `*r10`
(longitudinal and lateral?), each divided by the car's mass (`car+0xE0`) times a factor; stores `*r9` at
`wheel+0x1BC` and a ratio at `wheel+0x80`. Not lifted yet ("piece of int"); `8265EDB8` (17 KB, the other big
per-wheel function) not either (Ghidra's "restarted to delay deadcode elimination").

**235 functions** run in the substeps (`~/fm2-round-state/stepfns.txt`), **154 kept** (round 75). The other 81: not
lifted 44, differ 33 (memory 25, big 3, stack 3, return 2), other 4. These are the core of the handling model.

### Tyre temperature, pressure, wear and grip: 826635B8 (code, 21 Dec; lifted, checks pending)

Per wheel and step (`dt` = param_f1). `w` = wheel (car+0x11D0 + 0x3C0 i), `t` = its tyre data (`*(w+0x3B0)`),
`surf` = the ground's grip factor (surface record +4; 1 with no contact). Temperatures are in °F, ambient fixed at 70.

    load  = w[0x264] + w[0x284]  (suspension + aero)  slide = |(w[0x288], w[0x290])|   (sliding velocity, m/s)
    speed = |v + omega x r| at the contact point     (car virtual +0x358 of the +0x4E0 interface, 82675398)
    slip' = w[0x220] (combined slip) * C(load) / C(0.425 m g)        (C = the piecewise curve at t+0x24, 8266E548)
    kL = load * t[0xB98] + 1      kS = slide * t[0xB94] + 1
    q  = |w[0x8] * w[0x300]| * kL * t[0xB88]  +  kL * kS * A(slip') * t[0xB8C] * surf     (0 off the ground)
    A  = piecewise linear through (t[0xB9C], t[0xBA0]), (t[0xBA4], t[0xBA8]), (t[0xBAC], t[0xBB0])

    tread k (w+0x2C, +0x30, +0x34; one edge, middle, other edge):
      dT/dt = (70 - T)(1 + speed * t[0xB84]) t[0xB78]  -  max(T - t[0xB80], 0) t[0xB7C]
              + q * (1 + e, 1, 1 - e)  +  h            e = the camber's share, clamped to +-t[0xBE4] over +-t[0xBE0]
    core (w+0x38):
      dT/dt = B(slip') kL kS t[0xBB8] surf  -  T t[0xBBC]  -  max(Tavg - t[0xBC0], 0) t[0xBC4]  -  h
      B through (t[0xBC8], t[0xBCC]), (t[0xBD0], t[0xBD4]);  h = min(T t[0xBD8], t[0xBDC]);  Tavg = mean(treads) + core
    pressure (w+0x3C): follows the gas law, p -> cold p (w+0x34C) * K(Tavg) / K(cold T, w+0x348) at rate t[0xBB4],
      K(F) = 0.5556 F + 255.37 (kelvin)
    wear (w+0x40), kept in 0..limit: += W1(Tavg) W2(p) q t[0xB90] * rate * dt      (tables t+0x754, t+0x824)

Then the two grip multipliers the tyre force uses, w+0x48 and w+0x4C (longitudinal and lateral, or the reverse: they
differ only in the camber table). With `f(x) = surf * scale * (table(x) - 1)`:

    grip = w[0x370] * (1 + f_temp(Tavg) + f_pressure(p) + f_wear(wear) + f_speed(speed) + f_camber)

Tables (82675708, linear with clamped ends): temperature t+0x6EC, pressure t+0x7BC, wear t+0x95C, camber t+0x88C and
t+0x8F4, t+0x9C4 (of `speed`). The scales are settings in memory (82A1C8F0 temperature, F4
pressure, F8 wear, FC camber; f_speed has none). The first three are also multiplied by 0 or 1 from car+0xFD8 (0 = tyre
heat, pressure and wear have no effect, and wear stays 0; 1 or 2 = they count). car+0xF10 set (an
assist preset) also skips the temperature, pressure and wear tables; car+0xF98 set makes both multipliers just w[0x370].

### Driver assists: 8266A198 (code, corrected C in `tools/decomp/cfix/8266A198.c`, 21 Dec; checks pending)

Per step, before the forces. Per wheel: spin w+0x8, time since the last release w+0x14, brake command w+0x18 (0-1, from
the brake pedal byte car+0x11C1 / 255), slip ratio w+0x1F0.
- **ABS** (on when car+0xF60 is set, a car with its own settings, or the pedal is under a limit): a limit for the front
  pair and one for the rear, each opening linearly with |steering byte car+0x11C2| / 127. A braked wheel whose slip ratio
  passes its limit (against its spin: it is locking) has its brake command zeroed and its timer restarted; the command stays zero until the timer passes
  the reapply time. A braked wheel off the ground has its command capped by what its last load could hold
  (`(t[0xB64] + w[0x33C]) g / max(..., 1e-4)`), clamped to 0..1. car+0xF0C says it acted.
- **Traction control** (car+0xF7C): the driven wheels' (car+0xD4C: 0 or 1 two wheels, 2 four) mean slip ratio (w+0x1F0) and slip angle (w+0x208)
  give a throttle cut in car+0xEFC: 0 below a threshold, 1 past threshold + 82A1C918, linear between; the threshold
  (car+0xF80, or +0xF84 above a set speed) is scaled down as the slip angle grows, with a floor per drivetrain.
  With car+0x11C8 = 1 it also takes spin off the driven wheels directly: spin += slide_long (w+0x290) / radius x a
  share that grows with the slip past car+0xF80.

### Tyre tables: 8266E318 (code, corrected C, 21 Dec; checks pending)

Builds the tables 826660C8 interpolates (0x198-byte rows): [0], [1] = first and last load, [4] row step and [5] its
inverse, [6] rows; [8], [9], [10] the same for the slip axis, [0xB] columns; then per row the slip at the peak, the peak
and the values. Axis loads are the source's kgf times 0.0980665 (100 N units). [2] = the load at which the peaks' trend
(a line through the first and last row's scale) would reach its maximum, and [3] = the smaller of that and the rated load.

## Coverage (8 Dec)

Physics tree (roots: the classes above, now including `CCarDynamics` and `CCarPartCollObj`): 1,380 functions, 1,028
ran in the routes, **613 kept** (verified lifted code in the kept build `out/lift-kept74p`).
