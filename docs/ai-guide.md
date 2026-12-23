# How the AI drives

What Forza Motorsport 2's own drivers do, read from the game's code and data and checked in running races. For how the cars
themselves behave, see [handling-guide.md](handling-guide.md).

## The short version

- **They drive the same physics as you,** on a plan. Each measures what its car can do, then works out how fast it can take each bend.
- **They never get more power than their car has.** Most get less: the slowest drivers have 70% of the engine.
- **They hardly cheat with grip.** The one case I saw is braking hard behind another car, where they get 30% more, so they don't ram
  you. That was 0.1 to 0.6% of the time.
- **Difficulty is the driver, not the car.** Easy uses 60 to 75% of the grip, hard 97 to 100%.
- **If you fall far behind, the leaders slow down.** Up to 20% less engine, from 60 to 500 m ahead, depending on the race.

## Do they cheat with power?

**No.** Checked three ways:

1. **In the code:** two places set how much of its torque an AI's engine gives. One takes the driver's skill (70 to 100%), and never gets above 100% for any driver in
   the game, also not when it is far behind. The other is for the start, where weak drivers get at least 85%.
2. **In running races:** every AI car's engine, every frame, in five arcade races (classes C, A, U, R) and a career race. The most was 1.0000, the least 0.62.
3. **Their cars:** weight, power, hidden torque factor and PI of all 48 cars were exactly the stock car's in the database.

So an AI that pulls away on a straight has more car, a better exit or your slipstream. **There is a hidden torque factor for each car,** but it is the same for you:
see [pi-guide.md](pi-guide.md).

The makers did build in a cheat: a "cheat level" that gives extra grip. All 20 levels have it at 0. One spare level, 22, has 1, and no
driver in career or arcade uses it.

## How it judges a corner

1. **At the start,** the game asks each AI's car three things, for every speed up to 97.5 m/s (218 mph): how hard it can corner, brake and pull.
   It uses the same sums that set up your car's steering and brakes. So an AI knows about its tyres, weight, wings and upgrades.
2. **For each point of the track, 2 m apart,** it takes the bend's sharpness, the banking, the slope, and whether the road goes over a crest.
   That gives the speed the car could just hold there.
3. **It uses a share of its grip:** 94% (with four-wheel drive 97% in corners and 96% for the brakes), times what its skill allows.
4. **Then it looks 250 m ahead and works backwards:** how fast can I be here and still brake in time? Cornering and braking share the
   grip, so it brakes less while it turns.
5. **It follows that speed** with throttle and brake, and steers for a point on its line further ahead the faster it goes.

So an AI brakes at the last moment its own sum allows. It doesn't learn, tire or get nervous. What makes it slower than it could be is only its
skill.

## Brakes and throttle

**It does both itself, by its plan, with ABS and traction control always on underneath.** It has the same two aids as you, fitted to every AI car, also in a race where
you turned yours off. But it doesn't drive on them in the same way: it hardly needs traction control, and it leans on ABS all the time.

**The throttle** is simple. It compares its speed with the plan for a point just ahead, and does one of these:

| Its speed is | It |
|---|---|
| more than 1 m/s below the plan | gives full throttle, until it is within 0.25 m/s |
| within 1 m/s | gives just enough to hold it, a little more or less by the difference |
| more than 1 m/s above | brakes, until it is back at the plan |

- So it is at full throttle most of the time it is on it: 84 to 88% on two tracks with real corners.
- It eases off by itself only when its front tyres are at their limit in some corners that are marked for it, when it slides wide, or when it is off the road with its
  tyres slipping.
- **Traction control hardly ever acts:** in 4.5% of the time on the throttle for fast cars, 0% for class A cars. The plan already asks for no more than the car can pull.

**The brake pedal is worked out, not felt for.** It presses 60% of the pedal, times the share of the grip that cornering leaves over. 60% is no accident: the brakes are
made so that it asks for exactly what the tyres can hold. So it brakes at the limit in a straight line, and less as it turns in. It presses the pedal in steps, a quarter of the way each
time, and lets it go by half.

**ABS then does the fine work.** For an AI car it is a different one from yours:

| | Lets a wheel go at | For |
|---|---|---|
| Yours, going straight | 1.5 times its best slip | 0.033 s |
| The AI's | 0.85 times its best slip | one step, 0.004 s |

It cuts in just *before* the tyre's best, and over 200 times a second, so the wheel hovers there. In races it acted in 55% of the braking on a fast track and 27% on a
slower one, and the tyres were past their best in only 8% and 3% of it.

**Without the aids** (two races each, on two tracks):

| | Tyres past their best while braking | Mean speed |
|---|---|---|
| As it is | 3-9% | 40.5 m/s |
| ABS off | 42-76% | 40.3 m/s |
| Traction control off | 3-8% | 41.0 m/s |
| Both off | 36-79% | 40.6 m/s |

So without ABS the AI locks its wheels or nearly so: its feet don't correct for it. That it hardly loses speed is because a sliding tyre here still
grips well. The differences in speed are too small to tell from chance with two races each.

## Skill

There are 20 levels. Level 1 is the best. At each part of the track a driver draws its share anew, between a least and a most:

| Level | Braking | Cornering | Engine |
|---|---|---|---|
| 1 | 100% | 100% | 100% |
| 5 | 96-98% | 96-98% | 98% |
| 10 | 90-93% | 90-93% | 93% |
| 15 | 80-84% | 76-84% | 83% |
| 20 | 60-75% | 60-75% | 70% |

| Difficulty | Level of the drivers in career |
|---|---|
| Easy | nearly always 20, in every event |
| Medium | 17 at first, faster as you level up: about 13 at level 20, 4 at level 45, 2 at level 50 |
| Hard | 1 to 5, mostly 1 |

**Better drivers can also use several lines** and change between them.

## What changes with your place

**You are ahead of an AI:** a bit more than 1 to 10 m (the weaker the driver, the more) and it always uses the most of its skill, on its best line. Further
back, at 250 to 1,600 m on the tracks with distances of their own, weak drivers also get some engine back: level 20 goes from 70% to 78%. No one gets over 100%.

**You are far behind an AI** (the best placed person counts, in a race with more than one):

- It starts at 60 to 100 m, or at 150 m (easy), 500 m (medium) or 790 m (hard) on tracks with distances of their own. It is full 20 to 60 m later.
- **The engine then gives 20% less and the driver uses its least grip.** In two races where the player's car stood still, all seven AIs got this,
  115 times out of 115.
- Much further ahead, from 400 to 3,000 m, the engine is cut by a distance of its own instead: 10 to 30% less.

## A bug: mistakes they never make

The game has six ways to hold back an AI that is far ahead, and it was meant to draw one:

| Meant | What it would do |
|---|---|
| Nearly always | nothing much |
| Now and then | think it can brake 5 to 10% harder than it can, so it goes in too fast |
| | a throttle foot that is 0.25 s late |
| | **a brake foot that is 0.8 to 0.9 s late** |
| | both feet 0.3 to 0.5 s late |
| | 20% less engine |

It draws a number from 0 to 1 and compares it with the chances in the database. But those are whole numbers such as 90 and 240, not parts of 1. So the
comparison never stops at any of them and **it always ends at the last: 20% less engine.** AI drivers that miss their braking point under pressure are in the game, and
were never switched on.

## Passing

Each driver also has one of 10 temperaments, the lower the bolder:

| | 1 | 10 |
|---|---|---|
| Follows at | 2.5 m | 5 m |
| Dares to pass where the lines cross | always | 20% of the time |
| Dares to pass a car hardly slower than it | always | 55% |
| Room it leaves beside a car | none | 0.35 m |
| Room it leaves at the track's edge | 0.2 m | 1.25 m |

This is from the database; I have read the code that loads it, not yet the code that does the passing.

## What you can do that it can't

- **Use all the grip there is.** Even the best plans with 94 to 97%.
- **Brake into the corner harder than its sum allows,** as it reckons on a flat share between braking and turning.
- **Go off the line** to defend or attack. It has a few fixed lines.

## What it has that you don't

- **Its tyres always grip as when new and warm.** Heat, pressure and wear change nothing for it, also when you race with tyre wear on.
- Its tyres never judder when they slide, and wind doesn't push it.
- Its pedals work at once and in proportion. Yours follow the trigger a little late, and the last bit of brake comes with a jump.
- It never runs out of fuel, and its engine never drops below a third of its power by wear.
- A crash doesn't bend its steering, and doesn't spoil its brakes, dampers, drag or downforce.
- 30% more grip when it has to brake hard behind a car.

## For developers

| Topic | Where |
|---|---|
| Skill, holding back, late feet, extra grip | `src/physics/ai_skill.cpp` |
| The speed plan | `src/physics/ai_speed.cpp` |
| The structures | `src/physics/ai.h` |
| Tables | `AISkills`, `AITemperaments`, `AIRubberbands`, `AIRubberbandModeChoices`, `TrackSpecificAI`, `EventParticipants`, `AIPlayers` |

- `FM2_AI_LOG=1` with the readable build writes each driver's decisions to the log.
- How its paths are made: [ai-paths.md](ai-paths.md).
- **Not read yet:** passing, how it picks a line in a corner, crash recovery, the start, and the Drivatar's learning.
