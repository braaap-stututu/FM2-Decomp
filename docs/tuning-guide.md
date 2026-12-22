# What upgrades and tuning really change

This is what Forza Motorsport 2 does with every upgrade and every tuning slider, read from the game's own code and its car
database. The companion is [handling-guide.md](handling-guide.md), which explains how the car then drives.

The code is `src/physics/tuning.cpp` and `src/physics/setup*.cpp`. The numbers per part come from `gamedb.slt`.

## The short version

- **Engine parts add up, they don't multiply.** Five parts of +10% make +50%.
- **Weight reduction is the strongest single upgrade.** The top level takes off about 22%, which helps in every direction.
- **Wider tyres help a little:** +1% grip per 10 mm.
- **Bigger rims only cost you:** 2.7 kg per inch-step, and nothing in return.
- **The brakes always fit the car.** The game sizes them to what your tyres can hold, so a brake upgrade isn't about power.
- **Lighter cars get softer springs, dampers and bars by themselves,** in proportion. You don't have to correct for it.

## Upgrades

Each number is for a typical car: the middle of all cars that can buy the part, against its own stock part.

### Engine

| Part | Street | Sport | Race | What it changes |
|---|---|---|---|---|
| Intake | +3.6% | +6.8% | +10.3% | torque, everywhere |
| Exhaust | +4.0% | +7.4% | +10.8% | the same |
| Fuel system | +3.1% | +6.1% | +9.1% | the same |
| Ignition | +2.8% | +5.7% | +8.5% | the same |
| Pistons and displacement | +4.8% | +8.5% | +12.6% | the same |
| Camshaft | +300 rpm | +600 rpm | +1,000 rpm | the redline, with torque curves of its own |
| Flywheel | -10% | -25% | -50% | its inertia: the engine revs up and down faster |

- **The percentages are added together, then applied once.** All five at race level give about +51% on a typical car.
- **None of these parts adds weight.** The lighter flywheel saves up to 9 kg.
- **Only pulling gets stronger.** Engine braking stays as it was.

### Turbos and superchargers

- **A turbo always costs a few percent of torque,** boost or not: up to 14%.
- **Its boost follows the engine's power.** The bigger the turbo, the more power it takes to spin it up and the heavier it is, so it
  comes in later.
- **An intercooler raises full boost only,** by 1 to 9% of torque. Off boost it does nothing.
- **A centrifugal supercharger** gives most at the redline, and mostly takes a little at low revs. **A positive
  displacement one** gives the same boost at all speeds.

### From the engine to the wheels

| Part | Street | Sport | Race | What it changes |
|---|---|---|---|---|
| Clutch | -10% | -30% | -60% | the time it takes to open and close |
| Gearbox | -10% | -20% | -50% | the time of a gear change |
| Driveline | -10% | -20% | -30% | its inertia |
| Differential | | | | how much it locks, and the top one can be tuned |

A better gearbox can also save up to 23 kg, a driveline 5 kg and a clutch 3 kg.

### Body, tyres and brakes

| Part | What it changes |
|---|---|
| Weight reduction | -2%, -10%, -22%. The balance between front and rear and the height of the weight stay the same |
| Tyre width | +0.1% grip per mm, +1.1 kg per step |
| Rim size | +2.7 kg per step. The wheel's outside size stays the same, so gearing does too |
| Brakes | +1%, +3%, +5% grip while braking |
| Bumpers, skirts, wings | each lowers body drag by 0.5 to 3%, but a race wing adds far more drag of its own than that |
| Springs, dampers, bars | the values, and with the top ones the sliders. No weight |

## Tuning sliders

A slider is stored as a place between a least and a most value. An untouched one sits exactly at the car's own standard value.

### Ranges that are the same for every car

| Slider | Least | Most | Untouched |
|---|---|---|---|
| Tyre pressure | 15 psi | 55 psi | 30 psi, on every car |
| Camber | -5° | +5° | front -0.5° on every car; rear 0 to -0.5° |
| Toe | -5° | +5° | front 0 on every car; rear 0 to -0.5° |
| Caster | 1° | 7° | 5°, on every car |
| Final drive | 0.5 | 6 | the car's own |
| Gears | 0.1 | 8 | the car's own |
| Differential, accelerating | 0 | 2,000 Nm | the car's own |
| Differential, off the throttle | 0 | 1,000 Nm | the car's own |
| Torque split, front | 1% | 99% | the car's own |

Springs, dampers, bars, ride height and downforce run between the part's own limits.

### What each does

- **Brake pressure.** At the middle, a full pedal asks for 1.67 times what your tyres can hold, so the wheels lock (or the ABS
  works). **At about 30% a full pedal asks for just what they can hold.** That's the place to start without ABS. At 100% it is 4
  times.
- **Brake balance.** In the middle, each axle gets the share its tyres can hold at 80 mph on a dry road. To the front from there,
  the front gets more and the rear less by the same factor. The game works that middle out again after each upgrade.
- **Springs, dampers and bars are per kilogram of car.** The car also always stands at the height you set, whatever springs
  it has.
- **Ride height** moves the weight up or down with the body, and changes the camber through the suspension arms.
- **Tyre pressure** changes grip, wear and how fast the tyre warms up. It also changes the slip at which it grips best.
- **Downforce** brings drag with it. On some cars a slider at its end also moves where the wing's force acts further out from
  the axle.
- **Differential.** The number is the torque it can hold back between the two wheels. More on the throttle means a steadier exit
  until it pushes wide; more off the throttle means a steadier entry.
- **Torque split** is made by gearing the two axles differently after the centre differential.
- **Gears.** The automatic gearbox works its shift points out from your gears and power: it changes up when the next gear
  would give at least as much power. So it adapts to any tuning.

### What follows by itself

After every change the game also works out again:

| | From |
|---|---|
| How far the wheels turn at each speed (with a pad) | the most the car can corner at, at that speed |
| How strong the brakes are, front and rear | the tyres, the weight and the wings |
| The brakes' strength at lower speeds | the downforce that is then missing |
| The automatic gearbox's shift points | the gears and the power curve |
| How long the springs are | weight, balance and ride height |

## Good to know

- **Two cars with the same parts can gain very differently.** The table shows the middle; some cars get 25% from a race
  intake, others 1%.
- **I read this from the code and the data; I haven't measured lap times for it.**
- **How sure is it?** The set-up code is written out in readable form and compared with the game's own, bit for bit, while the
  game sets its cars up.

## For developers

| Topic | File in `src/physics/` |
|---|---|
| What the database gives a car, with the game's column names | `car_data.h` |
| The sliders | `tuning.cpp` |
| Steering, gears, differentials, bars, assists, wings, brakes, shift points | `setup.cpp` |
| Weight and inertia; engine; wheels and springs; tyres | `setup_body.cpp`; `setup_engine.cpp`; `setup_wheels.cpp`; `tyre_tables.cpp` |

One name in the database is misleading: `RearToqueSplit` holds the **front's** share.
