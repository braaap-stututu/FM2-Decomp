# The game's handling files

What each file with handling numbers does, which settings work, and how to change them. Every name below was looked up in the game's code to see what reads it.

## The short version

- **Nothing needs unpacking but the cars.** The main files are plain text in `Media/`.
- **Most of a car's handling isn't in those files but in the database,** `Media/DB/gamedb.slt` (SQLite).

| File | What it sets | For |
|---|---|---|
| `physics/PhysicsSettings.ini` | The rules: aids, slipstream, gusts, brake pedal, slider ranges | all cars |
| `physics/surfaceTypes.xml` | 38 kinds of ground and wall | all tracks |
| `DB/gamedb.slt` | Weight, engine, gears, tyres, springs, wings, every upgrade | each car and part |
| `cars/<car>.zip`: `Physics/MAXData.xml` | The car's shape for crashes | each car |
| `ControllerFFB.ini`, `ControllerRumble.xml` | A racing wheel's and a pad's feel | the player |
| `physics/CollObjects.ini` | Shape and weight of cones and signs | loose objects |

`cars/GlobalCarAttribs.xml` and each car's `CarAttribs.xml` sound like handling but are about looks: driver, shadow, dirt.

## How they come together

1. When the game starts it reads `PhysicsSettings.ini`, then `surfaceTypes.xml` and `CollObjects.ini`, once. So a change needs a restart.
2. When a car is loaded it reads `MAXData.xml`, then the car's rows from the database. **Where both have a number, the database wins:** the wheelbase, track widths and ride heights in
   `MAXData.xml` do nothing. The parts fitted and the tuning sliders come on top.
3. 239 times a second, each wheel looks up the ground under it in the surface table, and its grip is the tyre's (database) times the surface's (xml) times the
   effects of heat, pressure, wear and camber (switches in the ini).

## Changing one

Put a changed copy in a mod folder, with the same path as in the game, and start the game. Take the folder out to undo it. The game's own files stay as they are.

```
Documents/fm2/mods/MyHandling/game/Media/physics/PhysicsSettings.ini
Documents/fm2/mods/MyHandling/game/Media/physics/surfaceTypes.xml
Documents/fm2/mods/MyHandling/game/Media/cars/<car>.zip/Physics/MAXData.xml      (a folder with the zip's name)
```

The game holds a list of checksums that has these files in it, but the port runs changed copies of the three above without complaint. For the database, a small patch is better than a
whole copy: see [modding.md](modding.md).

**Tried in the game** (test track, 8 fast cars, mean):

| Change | Braking from 100 to 5 mph with ABS | Without ABS | Cornering at 60 mph |
|---|---|---|---|
| None | 66 m | 68 m | 1.45 g |
| Asphalt's and other 100% surfaces' `FrictionScale` 1 to 0.7 | 84 m | 96 m | 1.06 g |
| `ABSOffBrakingFrictionScale` 1.05 to 0.70, with far more drag | 59 m | 85 m | 1.42 g |

The drag came from the hidden `HighSpeedDragScale1` (below). It cut the mean top speed from 181 to 116 mph, and it helps cars brake: that is why they stop sooner with ABS.

## PhysicsSettings.ini

**Safe to play with:**

| Setting | Now | What it does |
|---|---|---|
| `TempAffectFrictionScale`, `PressureAffect…`, `WearAffect…`, `CamberAffect…` | 1 | How much each changes grip. 0 = not at all |
| `CarGravityScale`, `AirbornGravityScale` | 1 | Gravity with wheels on the ground, and in the air |
| `PerTireOffGroundGravityScale` | 1.02 | A little more gravity for each wheel off the ground |
| `ABSOffBrakingFrictionScale` | 1.05 | Extra braking grip with ABS off |
| `StabilityManageSpeed`, `TractionControlSpeed` | 15 | mph below which these aids act differently |
| `TCSFullEffectFricDiff` | 0.5 | How far past its limit a wheel spins before traction control cuts all it can |
| `TCSFullSteerSlipScale` + RWD, FWD, AWD (and `AI`) | 1.0, 1.16, 0.91 | Traction control's limit as the driven wheels slide sideways |
| `NoABSSlipDef…`, `NoABSBrakeTravel`, `NoABSDisableTime` | | A hidden, loose kind of ABS for players who turn it off |
| `NormRearSlipAngleToCountersteer` | 50 | How far the rear must slide, in times its best slip, before countersteering turns the wheels at another rate. 50 is never reached: lower it to try it |
| `FricCamberOffset…` | | How much a tyre's best camber moves with cornering |
| `CarObjObjCollTorqueScale…`, `CarObjWorldColl…` | 0.55-0.65 | How much a crash turns the car round, against other cars and objects, and against walls |
| `CarObjDamageScale`, `RevLimitEngineDamageAmount`, `EngineDamage…` | | Damage from objects; from the rev limiter; a damaged engine's stutter |
| `FuelConsumptionScale` | 1 | Fuel use |
| `BrakeInputScale\…` | | The pedal's curve: 40% pressed brakes at 40%, just short of the end at 57%, the very end at 85% |
| `ControllerDelays\…` | 5, 20, 12 | How fast throttle, brake and handbrake can follow the pad |
| `Drafting\…` | | The slipstream's length and strength at 40 and 150 mph |
| `WindInstability\…`, `SlidingInstability\…` | | Small gusts at speed; judder of sliding tyres |
| `GimbalLock\…` | | The invisible help against rolling over |
| `CarTuning\…` | | The ranges of the tuning sliders |
| `FullThrottleShiftDownSafetyScale` | 0.85 | How close to the redline an automatic may shift down |

**Leave alone:** `CarPhysicsUpdateHz` (239, all of the handling is tuned for it), `TimeScale`, `UseVertexNormals`, `CarCollSphereMinDistAboveGround`.

**They do nothing** (the game reads them in but I found no code that uses them): `SlowMotionTimeScale`, `SkidGraphics…`, `SkidAudio…`, `StartingClutchOutRPMFrac…`,
`SteerDefCountersteerRate`, `SteerDefDynSteerFindPeakRate`, `CockpitCamZOffset`, `ClutchWearSpeed`, `TuneABS…`, `TuneBrakePressure…`, `SteeringWheelFilter\Correct…`, all of `Networking\`.
`RacingLineFric…` has code, but the game never lets it matter.

### Hidden settings

The game also looks for these names, which aren't in the file. Add a line and it works; I tried the first two kinds.

| Add | It is | What it does |
|---|---|---|
| `ABSDurationAI` | 0 | s an AI car's ABS lets go for |
| `HighSpeedDragSpeed0MetersSec`, `…Speed1…`, `HighSpeedDragScale0`, `…1` | 102.8, 116.2, 1, 1.5 | More drag from 230 mph on, up to 1.5 times at 260 mph: a soft limit on top speed |
| `SteerFrictionClamp` | 1.2 | From how much front slip steering further is held back |
| `RotorTempHeat`, `RotorTempCoolAlways`, `RotorTempCoolWithVel` | 0.003, 0.1, 0.005 | How brake discs heat and cool |
| `SteerTorque\…`, `WheelMapping\…` | | A racing wheel's force feedback and steering; names in `src/physics/settings.h` |

Without a section, put lines at the top of the file.

## surfaceTypes.xml

One block for each kind of ground. The tracks give each piece of road its number by the order in this file, so **don't add, remove or reorder them.**

| Setting | What it does |
|---|---|
| `FrictionScale` | Grip. The strongest setting here |
| `HeatTireScale` | How much sliding on it heats and wears tyres |
| `OffRoadness`, `OffRoadDryPeakSA` | At 1, a tyre grips best at this angle, in degrees, instead of its own |
| `VelDepFriction` | Drag: none up to the speed `VelPeak0`, growing to `LongCoeff` (a share of the weight on the wheel) at `VelPeak`. Speeds in m/s: times 2.24 for mph |
| `Bumpiness` | Height in m, and how close together |
| `BodyCollFriction`, `CollElasticity`, `Springiness`, `CarDamageScalar` | How a car scrapes along it, bounces off it, sinks into it, and gets damaged |
| `IsPenaltySurface` | Whether it can cost you a time penalty |
| `SteerTorque` | What a racing wheel feels on it |

`OffRoadWet…` seems unused.

Some of the odd ones: walls and guard rails have 0.2 grip, but 1.8 to 2.2 times the scrape. `Quicksand` and `SlowGrass` are made to stop cars that cut corners: their drag starts at 18 and 40 mph and grows fast.

## The database

Most tuning people mean by "handling" is here. What each part gives is in [tuning-guide.md](tuning-guide.md).

| Table | Holds |
|---|---|
| `Data_Car` | Steering angle and speed (`Steer…`), drag and downforce of the body, sizes, class |
| `List_UpgradeWeight` | Weight, and where its centre is |
| `List_TireCompound`, `List_TireFrictionCurve`, `List_TireAffectCurve` | Tyre grip, its curve against slip, and against heat, pressure, wear and camber |
| `List_SpringDamperPhysics`, `List_AntiSwayPhysics` | Springs, dampers, ride height, roll bars, and the sliders' ranges |
| `List_AeroPhysics` | Wings |
| `List_UpgradeBrakes`, `…Differential`, `…Transmission`, `…Clutch` | Brakes with ABS, differentials, gears, clutch |
| `Data_Engine`, `List_TorqueCurve`, `List_UpgradeEngine…` | Engines |

`List_TireCompound` is shared by all cars: one number there changes every car on that tyre.

## The other files

- **`MAXData.xml`:** a box and 20 balls that stand for the car's body in crashes. `RadiusScale` and `PosScale` grow or shrink them all. They change what it hits, not how it corners: with them
  77% as big, cornering stayed the same to the last digit.
- **`ControllerFFB.ini`:** a wheel's general feel. `Spring…` pulls it to the middle, fading in between speeds 1 and 10 and out as the rear slides; `Damper…` makes it heavier; `DynFFB…` is
  the strength of what comes from the tyres. `Inertia…` and `Friction…` are 0: off.
- **`ControllerRumble.xml`:** for each event, three points of "this strong gives this much rumble", for the left and right motor.
- **`CollObjects.ini`:** each cone, sign or box as balls with a weight, and its surface number.

I didn't try changes to `ControllerFFB.ini`, `ControllerRumble.xml` and `CollObjects.ini` in the game; what they do comes from their names and the code that reads them.
