# How a car's performance index (PI) is worked out

Read from the game's code and checked: worked out again for 48 cars, it gives the number in the game's own database for each one.

## The short version

- **A small neural network rates the car.** Its makers trained it beforehand; the game only runs it. The file is called
  "car performance prediction".
- **It sees 18 numbers:** how hard the car brakes, corners and pulls at set speeds, how easily it turns, and which wheels are driven.
- **It doesn't see everything.** Gearbox, clutch, flywheel and driveline make a car faster and add **no PI at all**.
- **Tuning sliders hardly change it.** It rates the parts.

## What goes in

| | At |
|---|---|
| The most it can brake | 50, 100 and 150 mph |
| The most it can corner | 50, 100 and 150 mph |
| The slip at which its tyres grip best | the same three |
| How hard it pulls, in the best gear | 25, 50, 75 ... 175 mph |
| How easily it turns: its weight and how far out that sits | |
| Driven wheels | front, rear or all |

The game works these out by formula, with the same functions that size your brakes. It doesn't drive the car. (It does drive a test for the
0-60 and top speed you see in the menu, but those don't count.)

**Top speed isn't an input,** though its range is still in the file.

**Worse parts can't raise the PI.** The network might think so, so the game also rates the car with 5 to 35% less torque and with weaker brakes, and takes the
highest.

**One car has a network of its own:** the 1972 Lotus Elan Sprint.

## From the network to the number you see

The network gives a number from 0 to 1. Each class covers a part of it, and within a class the shown number rises evenly:

| Class | Network | Shown |
|---|---|---|
| D | up to 0.265 | 100-400 |
| C | up to 0.3565 | 401-550 |
| B | up to 0.4596 | 551-700 |
| A | up to 0.585 | 701-850 |
| S | up to 0.72 | 851-998 |
| U | above | 999 |

Race cars (R classes) keep their class whatever their number.

## What each upgrade adds

Middle of 16 cars around classes D/C and B/A, in shown points, next to what it gave on the test track ([tuning-guide.md](tuning-guide.md)):

| Upgrade, top level | PI | What it gives |
|---|---|---|
| Race tyres | +140 | +16% grip in corners, 11% shorter braking |
| Engine, all five parts | +138 | 20% quicker to 100 |
| Weight, -22% | +112 | 12% quicker to 100, +3-6% grip, 6% shorter braking |
| Sport tyres | +84 | +10% grip |
| Street tyres | +61 | +7% grip |
| Weight, -10% | +49 | |
| Tyres 40 mm wider | +38 | +4% grip |
| One engine part of +10% | +34 | |
| **Brakes** | **+1** | **3.5% shorter braking** |
| **Flywheel** | **0** | **0-60 3% quicker** |
| **Gearbox** | **0** | **0-100 1.4% quicker** |
| **Clutch** | **0** | **0-100 2% quicker** |
| Driveline | 0 | next to nothing |
| Race wing and bumper | -8 | more grip in fast corners for class A and up, 7% less top speed |
| Rims, three sizes up | -3 | a little worse |

**So to win within a class limit:**

1. Fit the flywheel, clutch, gearbox and brakes first. They are free, or nearly.
2. Then spend the points on tyres, weight or engine, whichever the track asks for.
3. In fast cars on fast tracks, race wings even give a few points back.

A gearbox or clutch that is also lighter (up to 23 kg) does cost a few points for that weight.

## A hidden number: every car's real torque

The database gives each car a factor on its torque that no menu shows. **The horsepower you see is before it.**

- The middle road car has 0.90, so it delivers 90% of what it says. They run from 0.70 (Ferrari Dino, Mercedes 300 SL) to 1.16.
- Race cars mostly have 1.00 to 1.06; some GT500 and cup cars more.
- **It is the same for you and for the AI,** and the PI does count it.

It is probably how the makers brought cars in line with real test figures, or allowed for losses on the way to the wheels; the code doesn't say.

## For developers

- `Index` in `src/physics/proving.cpp` is the whole sum; the test `pi` compares it with the game's (825B7080, 825B6D40, 827EE658): identical.
- `Media/AI/PerfPrediction/carperfpred.nn`: 18 inputs, layers of 33, 11, 4 and 1, each 1 / (1 + e^-x). `carperfpredcnst.bin`: the ranges.
- The factor is `Data_Car.GameTorqueScale`.
