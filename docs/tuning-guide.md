# What upgrades and tuning really change

This is what Forza Motorsport 2 does with every upgrade and every tuning slider, read from the game's own code and its car
database. The companion is [handling-guide.md](handling-guide.md), which explains how the car then drives.

The code is `src/physics/tuning.cpp` and `src/physics/setup*.cpp`. The numbers per part come from `gamedb.slt`.

## The short version

- **Race tyres are the best upgrade there is:** about 15% more grip in corners and 10% shorter braking.
- **Then less weight:** at the top level, 0-60 is 8% quicker, braking 6% shorter, and there's 3-6% more grip in corners.
- **Engine parts add up, they don't multiply.** Five parts of +10% make +50%.
- **Without ABS, set the brake pressure to 34-35%.** That stops from 100 mph about 9% shorter than the standard 50%.
- **With ABS, 38-40%** is best, but only by 3%.
- **Leave tyre pressure and camber alone.** The standard values are already the best for grip.
- **To get more grip out of corners,** stiffen the rear or soften the front. A little at a time: too much and the car spins.
- **Flywheel, clutch, gearbox and brakes add almost no PI** ([pi-guide.md](pi-guide.md)), so fit those first in a class race.
- **Bigger rims only cost you.** Race wings only pay in fast cars on fast corners.

## How this was measured

Most numbers here were driven, not only read from the code. A test inside the game takes the cars of a race, puts each on endless flat
tarmac with the setting to try, and drives it by the game's own physics: braking from 100 mph, a full-throttle start, and
corners at 50, 90 and 130 mph.

- **40 cars** from five classes (C, A, and up to the fastest race cars), about 1,000 settings each. Race parts and tyres: 24 cars.
- Each number is the middle of all cars. Repeating a test changes it by 0.1% (braking: 0.5%).
- **What it can't tell:** the road was flat and dry. Bumps, kerbs and hills are where springs, dampers and ride height matter
  most, so for those this only shows the smallest part. And it was a machine driving: it always holds the pedal the same.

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

### What they gave on the test track

| Upgrade, top level | Brakes from 100 mph | 0-60 | 0-100 | Grip in corners |
|---|---|---|---|---|
| Race tyres | 11% shorter | 6% quicker | 3% quicker | **+16%** |
| Sport tyres | 7% shorter | 4% quicker | 2% quicker | +10% |
| Street tyres | 5% shorter | 3% quicker | 1% quicker | +7% |
| Weight, -22% | 6% shorter | **8% quicker** | **12% quicker** | +3 to +6% |
| Weight, -10% | 2.5% shorter | 4% quicker | 6% quicker | +1 to +3% |
| Engine, all five parts | the same | 13% quicker | 20% quicker | the same |
| Tyres 40 mm wider | 3% shorter | 2% quicker | 1% quicker | +4% |
| Brakes | 3.5% shorter | the same | the same | the same |
| Flywheel | 1% shorter | 3% quicker | 2% quicker | the same |
| Clutch | the same | 0.5% quicker | 2% quicker | the same |
| Gearbox | the same | 0.7% quicker | 1.4% quicker | the same |
| Driveline | the same | the same | the same | the same |
| Rims, three sizes up | 0.1% longer | 0.3% slower | 0.3% slower | -0.1% |

- **More engine helps slower cars most.** The fastest race cars already have more power than their tyres can use.
- **Wider at the rear only** makes the car push wide more and gives slightly less grip in corners (-0.5%).
- For the tyres only their peak grip was tested. Better compounds also reach it at less slip, so they answer faster.

### Body, tyres and brakes

| Part | What it changes |
|---|---|
| Weight reduction | -2%, -10%, -22%. The balance between front and rear and the height of the weight stay the same |
| Tyres | Street, sport and race: +7.5%, +11% and +18% peak grip against the most common stock tyre. No weight |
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
  works). At 30% it asks for just what they can hold by the game's own sum, but that is a little careful. Measured, from 100 mph,
  against the best without ABS:

  | Pressure | Without ABS | With ABS |
  |---|---|---|
  | 25% | +32% | +37% |
  | 30% | +12% | +17% |
  | **34%** | **shortest** | +6% |
  | 36% | +6%, the front wheels lock | +3% |
  | **40%** | +5% | **+3%** |
  | 50%, standard | +10% | +6% |
  | 70% and more | +12% | +7% to +17% |

  - **Without ABS the best point is sharp.** Of 40 cars, 35 had it between 33 and 37%, five of the fast race cars at 41 to 43%. So start at
    34% and go up until the fronts just lock.
  - **Locked wheels cost only some 6 to 12% of the distance, but all of the steering:** with half steering a car turned 30 to 70 degrees
    while braking, and with locked wheels about 3.
- **Brake balance.** In the middle, each axle gets the share its tyres can hold at 80 mph on a dry road. To the front from there,
  the front gets more and the rear less by the same factor. The game works that middle out again after each upgrade.
  - **A touch to the rear stops shorter:** 47% with 36% pressure gained another 4% without ABS. At 44% many cars already spun.
  - **With ABS nothing spins:** 40% stopped 5% shorter than the middle.
- **Traction control off** gave a slightly quicker start on most cars (0-60: 1%), but on the most powerful ones it made it up to 11%
  slower, with the throttle held flat.
- **Springs, dampers and bars are per kilogram of car.** The car also always stands at the height you set, whatever springs
  it has.
  - **On a smooth road, stiffer or softer all round changes next to nothing** (within 2%).
  - **The balance between front and rear does.** Softer front springs or a stiffer rear bar gave +2 to +5% grip in slow corners, as
    most cars push wide. **At 90 mph the same change made class A cars spin** when the steering came quickly. The softest
    front bar is the mild version: +1 to +2%.
  - **The other way round** (stiff front, soft rear) costs 2 to 5% and makes the car safe.
  - **Dampers** hardly matter on a flat road. Only the stiffest bump setting made braking 1% longer.
- **Ride height** moves the weight up or down with the body, and changes the camber through the suspension arms.
  Low is better, but only by up to 1% in corners.
- **Tyre pressure** changes grip, wear and how fast the tyre warms up. **The standard 30 psi is the best for corners** (29 to 33 on every
  car): 20 psi costs 4%, 40 psi 3%, 50 psi 9%. Braking is best a little lower: 23 psi stops 2.6% shorter.
- **Tyre temperature:** 160 to 220 °F grips best. Cold tyres (60 °F) have 3% less grip, overheated ones 0.6% less.
- **Camber.** The standard is best or as good as best for corners. On both axles, -2° costs 0.5% and -4° 3%; braking gets 0.4 and 2.5% longer.
  This was with stock-like springs on a flat road; a car that leans more can want a little more.
- **Toe.** Rear toe of +1° gives 3 to 4% more grip in corners, but makes the car nervous: it spins far more easily. Front toe of
  -0.5° makes it answer sharper. Both cost 1% of top speed at 1°.
- **Caster** made no measurable difference to grip.
- **Final drive.** The standard is right for most cars. 5 to 10% shorter makes 0-60 1% quicker; 20% either way makes it slower.
- **Downforce** brings drag with it. A typical race wing and bumper cost 7% top speed.
  - **In class C they gave no grip worth having,** even at 130 mph.
  - **In class A they gave 1% at 90 mph and 4% at 130 mph.**
  - More front wing alone gives more grip and less push; more rear wing alone makes the car steadier and grip slightly less.
  - On some cars a slider at its end also moves where the wing's force acts further out from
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

## Example: an R class car set up for the most grip

The McLaren F1 GTR (R2, 1,100 kg, 40% of it in front, rear-wheel drive). R cars take no upgrades and their ride height is fixed, so all
of this is sliders. The wings stayed as they were. A search on the test track (`tools/decomp/deck/tune_search.py`) kept what cornered
hardest at 50, 90 and 130 mph without spinning out of corners.

| Slider | Front | Rear | Stock car's weak point it works on |
|---|---|---|---|
| Tyre pressure | 28.5 psi | 30 psi | almost nothing |
| Camber | -1.2° | 0° | almost nothing |
| Toe | -0.1° | +0.4° | makes the rear settle (without it: 1.2 points less) |
| Springs | 28 | **20, the softest** | with the bars: which tyres carry the car in a corner |
| Anti-roll bars | **40, the stiffest** | 8 | the same |
| Bump, rebound | 16, 19 | 13, 19 | almost nothing for steady grip |
| Differential | accelerating **0**, off the throttle 950 Nm | | turns in better, and no longer spins on the throttle |
| Brakes | pressure **36%**, balance **46%** | | stops 16% shorter without ABS |

- **On the test track: 10% more grip in corners** (1.83 g for 1.58 at 50 mph, 2.35 for 2.21 at 130), with the same top speed.
  Most of it is springs, bars and the open differential together. Left at stock one at a time, the gain drops to 5.3%
  (differential), 5.5% (springs) or 6.2% (bars).
- **In that corner the car stands on three wheels:** the inside front is off the ground. Why the grip rises as much as it does then isn't
  wholly worked out.
- **On real tracks it gave next to nothing,** with the game's AI driving alone. Mean laps, in seconds:

  | Track | Stock | Only the brakes set | All of it |
  |---|---|---|---|
  | Sebring Short | 58.7 | **58.3** | 58.7 |
  | Tsukuba | 50.05 | **49.85** | 49.9 |
  | Laguna Seca | 79.4 | **79.1** | 79.6 |

  - The same set-up repeats within about 0.2 s, and Laguna Seca has only two laps each. So only the brakes' gain is sure, and mostly at Sebring.
  - Springs this soft ran into their stops for 30% of the lap at Laguna Seca (stock: 4%). Told to corner 5% faster there, the car slid
    and lost 5 to 19 seconds a lap.
  - The AI can't show all of it. It plans its corners from tyres, weight and wings, so it doesn't know the car grips more, and told to go
    faster it drove worse. A person may find more of the 10%.
- **So, for a race:** set the brakes, open the differential for power, keep the front bar stiff and the rear soft, and keep the
  springs stiff enough to stay off their stops on bumps. Only the first of these is tested on tracks by itself.
- **It isn't for every car.** An earlier set-up like this one gave other R1 and R2 cars 5 to 7%, but R3 and R4 cars spun with it.

## Good to know

- **Two cars with the same parts can gain very differently.** The table shows the middle; some cars get 25% from a race
  intake, others 1%.
- **Few lap times.** Most tests are single manoeuvres on a flat road. A lap also has bumps, kerbs, and you: see the example above
  for how much that can matter.
- **How sure is it?** The set-up code is written out in readable form and compared with the game's own, bit for bit, while the
  game sets its cars up.

## For developers

| Topic | File in `src/physics/` |
|---|---|
| What the database gives a car, with the game's column names | `car_data.h` |
| The sliders | `tuning.cpp` |
| Steering, gears, differentials, bars, assists, wings, brakes, shift points | `setup.cpp` |
| The test track: how to try a setting yourself | `proving.cpp`, with `tools/decomp/deck/proving.py`; `tune_search.py` searches for a set-up |
| Weight and inertia; engine; wheels and springs; tyres | `setup_body.cpp`; `setup_engine.cpp`; `setup_wheels.cpp`; `tyre_tables.cpp` |

One name in the database is misleading: `RearToqueSplit` holds the **front's** share.
