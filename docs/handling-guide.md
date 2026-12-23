# How cars handle in Forza Motorsport 2

A plain guide to what the game does with your car, taken from its own code. You don't need to read code to use it. The
last section says where each part is, for those who do.

**Where the numbers come from:** the readable physics code (`src/physics/`), the game's settings and car database, and
values read from running races on 22 December 2026. Two cars serve as examples: a stock **2006 Mitsubishi Eclipse GT**
(front-wheel drive, 1,575 kg) and the **2006 Audi R8 race car** (rear-wheel drive, 900 kg).

## The ten things that matter most

1. **Cars grip about 40% better than their listed figures.** A hidden factor multiplies every tyre's grip by about 1.43
   (1.24 on race tyres). The Eclipse's own statistic says 0.93 g; most road cars in a race hold 1.2 to 1.4 g.
2. **That extra grip doesn't tip or spin the car.** It pushes the car, but is left out of the forces that roll, pitch and
   turn it. This is a big part of why FM2 feels stable.
3. **Two tyres share a load better than one.** A tyre's grip per kilo drops by a quarter from no load to 1,000 kg.
   Anything that shifts weight onto one tyre costs grip.
4. **Grip fades gently past the limit.** At twice the best slip a tyre still has 95 to 98% of its grip, and at three
   times 83 to 93%. Slides cost time slowly, not suddenly.
5. **Braking and cornering share one budget.** What you use for one isn't there for the other.
6. **On a pad, the game steers for you, up to a point.** The stick asks for a share of a best angle for your speed, and
   holding it fully over adds a little more.
7. **Tyres like 180 to 200 °F and 30 to 35 psi.** Being cold costs only 1 to 3%. Overheating costs up to 5% grip, and
   up to four times the wear.
8. **Tyre wear is free until it's halfway.** Then it bites: -4% at three quarters, -23% when fully worn.
9. **Following closely cuts drag by up to 28%, and front downforce by up to 53%.** Faster on the straight, worse in the
   corner.
10. **AI cars use the same physics with a few exemptions.** Tyre heat, pressure and wear don't change their grip, and
    they never run out of fuel.

## Tyres

### How grip builds and fades

A tyre only makes force when it slips a little: sideways (the slip angle) or forwards (spinning faster or slower than the
road). The curve has the same shape for every tyre. "1x" is the slip where that tyre grips best.

| Slip | Share of the best grip |
|---|---|
| 0.25x | 57% |
| 0.5x | 90% |
| 0.75x | 99% |
| **1x** | **100%** |
| 1.5x | 99% |
| 2x | 95-98% |
| 3x | 83-93% |
| 5x | 73-83% |

Half the best slip already gives 90% of the grip, so there's little to gain by pushing right to the edge, and it adds heat.

Sideways and forward slip are combined into one number, which is then looked up in this curve. That is the shared budget
of braking and cornering.

### Compounds

The best slip angle gets smaller as tyres get grippier. Road tyres slide more progressively; race tyres are sharper.

| Database number | Found as | Grip per kilo at a 400 kg load, against number 3 | Best slip angle, light to heavy load |
|---|---|---|---|
| 1 | stock on 18 cars | 0.93 | 8-14° |
| 4 | stock on 8 cars | 0.97 | 7-12° |
| 3 | stock on 104 cars | 1.00 | 6-10° |
| 5 | stock on 94 cars; upgrade level 1 | 1.03 | 5-8° |
| 6 | stock on 12 cars; upgrade level 2 | 1.07 | 4.5-6° |
| 7 | upgrade level 3 | 1.13 | 4-5° |
| 8 | stock on 74 race cars | 1.13 | 4-5° |

These include the hidden factor, before tyre width and size, which change grip and slip further per car. Number 8 has a
much better curve than 7 but a smaller hidden factor. **On paper they push the car equally hard. The race tyre also
turns, rolls and pitches it harder**, because less of its grip is the kind that leaves those out.

### Speed

- **Standing still to about 34 mph (15 m/s):** up to 34% extra grip, fading out as you speed up. It helps in hairpins.
- **Under power, 11 to 34 mph:** the hidden factor fades in for acceleration, from nothing to all of it. Launches spin the
  wheels more easily than the tyre's grip suggests.

### Temperature

Air and road are always 70 °F. Tyres start at 120 °F.

| Tread temperature | Grip | Wear rate |
|---|---|---|
| 60 °F | 97% | 0.7x |
| 120 °F | 99% | 0.9x |
| **180-200 °F** | **100%** | 1x |
| 240 °F | 99% | 1x |
| 260 °F | 98% | 1.3x |
| 280 °F | 97% | 2.3x |
| 300 °F and up | 95% | 4x |

- Heat comes mostly from **sliding past about 75% of the best slip**, more with load and with sliding speed. At
  75% that heat is a tenth of what it is at 110%.
- **Big slides heat the core** (from about 1.8x the best slip). The core passes heat on to the tread for a while after.
- Tyres cool faster the faster you go, and much faster above 240 °F.
- Each tyre has three temperatures across its width. **Camber moves the heat to one edge**: at 5° that edge gets
  60% more and the other 60% less.

### Pressure

Pressure follows temperature: 30 psi at 120 °F becomes about 34 psi at 200 °F.

| Hot pressure | Grip |
|---|---|
| 20 psi | 95% |
| 25 psi | 98% |
| **30-35 psi** | **99-100%** |
| 40 psi | 98% |
| 45 psi | 95% |
| 50 psi | 91% |

Set cold pressure so the **hot** pressure lands around 30 to 35. For normal running that's about 26 to 31 psi cold.
Higher pressure wears a tyre slightly less.

### Wear (when it's on)

| Worn | Grip, road tyre |
|---|---|
| up to 50% | 100% |
| 75% | 96% |
| 90% | 86% |
| 100% | 77% |

### Camber

What counts is the tyre's lean **against the road**, after body roll and suspension travel, not the number in the menu.

| Lean against the road | Cornering grip leaning into the corner | Leaning out of it |
|---|---|---|
| 0-1° | 100% | 99.7% |
| 2° | 99.5% | 98.8% |
| 3° | 98% | 97% |
| 5° | 94% | 93% |
| 8° | 62% | 62% |

So use enough negative camber that the outside tyre stands about upright, or leans in slightly, in a hard corner. Past 6°
grip falls off a cliff. Camber costs a little straight-line grip as well.

## Surfaces

| Surface | Grip | What else |
|---|---|---|
| Asphalt, concrete | 100% | concrete without a time penalty 101.5% |
| Rumble strips | 100% | bumps up to 4 cm: they unsettle the car, not the tyre |
| Brick | 95% | bumps 3 cm |
| Grasscrete | 90% | |
| Grass, dirt | 80% | drag above 40 mph; bumps 4 cm |
| Gravel, sand | 80% | **very strong drag above 45 mph**; bumps 6 cm |

- **Off-road drag starts at 40 to 45 mph and grows with speed.** Below that, grass and gravel hardly hold you back. At
  90 mph gravel slows you by roughly 2 g; grass by about a quarter of a g.
- On grass a tyre grips best at about 20° of slip, and on gravel at 30°. Larger steering angles pay off there.
- Off-road hardly heats or wears tyres.
- Being on or off the racing line makes no difference. The code for it is there, but the game never uses it.

## Steering

**With a pad**
- Every car has a table of best steering angles by speed. The stick asks for a share of that angle.

  | Speed | Eclipse GT, full stick |
  |---|---|
  | up to 15 mph | 35° |
  | 24 mph | 22° |
  | 39 mph | 9° |
  | 53 mph | 5° |
  | 63 mph and up | 4° |

- **Holding the stick fully over** slowly adds more angle, up to 10° a second, as long as the front tyres aren't sliding
  yet. They won't turn in further once the fronts are 20% past their best.
- **Catching a slide, straightening up or going slowly**, those limits are lifted and the stick has the full angle.

**With a racing wheel**
- None of the grip limits apply. The wheel sets the angle.
- The first 14% of travel gives only half its share, for precision around the centre.
- At 67 mph (30 m/s) and above, you get 35% of the full angle, unless you're catching a slide.

**What you feel in a racing wheel** (it changes nothing about how the car drives):
- The front tyres straightening themselves. It's strongest at about 0.6 to 0.75x their best slip and nearly gone at 1.4x, so **a wheel
  that goes light means the front is letting go**.
- The engine pulling the wheel aside from about 0.3 g of drive per front wheel, and more on one side than the other.
- Random kicks from rumble strips, grass and gravel. Asphalt gives none.
- More push as the rear slides, from 1.7x its best slip on.

**All cars** turn the inner front wheel more than the outer one, as real cars do.

## Hidden help every car gets

These are the same for all 310 cars, and no menu turns them off.

- **Rear tyre help:** with the wheels nearly straight (under half a degree) and the rear tyres below 70% of their best
  slip, the rear gets 25% more sideways force. The game's name for this says it cures cars "listing". It keeps them calm
  on the straights.
- **A limit on how fast tyres can spin the car round.** It comes in between 22 and 45 mph; below that it's ten times
  looser. Low-speed corners are where you can rotate the car.
- **Rollover help:** past about 30° of lean a spring pushes the car back upright, and past about 35° the roll is stopped
  outright. Rolling a car is close to impossible.
- **Heavier wheels at low speed:** wheels are up to four times harder to spin up or lock when slow, which keeps them steady.
- **Tyres judder when they slide** past their best (player only): the load jumps up and down by about a quarter, 2 to 7
  times a second. It's what makes a slide feel rough.
- **Wind** (player only): tiny random shoves that grow with the square of speed, mostly up and down.

## Driver aids

| Aid | What it does |
|---|---|
| **ABS** | Lets go of a wheel for 0.03 s when it slips past 1.5x its best going straight. The more you steer, the sooner it steps in: at 0.25x in front and 0.97x at the rear at full lock. So braking with a lot of steering lets the front brakes go early |
| **Traction control** | Above 15 mph it starts cutting power at 0.7x the best slip, with none left at 1.2x. If the driven tyres also slide sideways, it steps in at 0.9x of that for four-wheel drive, unchanged for rear drive and 1.16x for front drive. Below 15 mph it does next to nothing |
| **Stability control** | Above 15 mph it brakes one side of the car once the rear slides past 1.5x its best angle, fully by 2.5x |

**Turning ABS off** gives you:
- **5% more braking grip.**
- A softer safety net instead: wheels are released at 3x their best slip, or at 1.2x (front) and 1.6x (rear) at full lock.
- That net only works up to **90% of the pedal**. Beyond that the wheels lock.

**Turning traction control off** pays most where it cuts early. It starts at 0.7x, where the tyre already gives 99% of
its grip, and slip a little past the best costs almost nothing.

## Brakes

- **The last bit of the trigger is a big step.** Up to 40% you get what you ask for. From 40% to just under full it only
  climbs to 57%, and full pedal jumps to 85%.
- **Brakes are weaker at low speed**, scaled per car: the Eclipse has 85% of its strength near a standstill, the R8 race car 37%.
- Upgrades also add grip under braking: +1%, +3% and +5% for levels 1 to 3.
- The throttle follows your trigger over 0.2 s, the brake over 0.05 s.

## Weight, springs and dampers

- **Anti-roll bars and springs decide which end loses grip first.** More roll stiffness at one end puts more weight on
  that end's outer tyre, and heavily loaded tyres grip less per kilo. Stiffer front: more understeer. Stiffer rear: more
  oversteer.
- **Bars don't change total weight transfer,** only how the ends share it. Lower and lighter is what cuts it.
- Stock dampers are always twice as firm in rebound as in bump.
- At the end of its travel a wheel hits a very stiff bump stop, and grip suffers as the load jumps. Too low and too soft
  is worse than slightly stiff.
- A lifted wheel can hardly pull the car down: at most a twentieth of the car's weight.

## Downforce and drag

- Both grow with the **square** of speed: twice the speed, four times the force. The R8 race car makes about 1,170 kg of
  downforce at about 180 mph, more than its own weight.
- **Downforce shrinks when the car isn't pointing where it goes,** to nothing at 45°. In a big slide you lose it when you
  need it most.
- **Downforce never crushes the springs.** Once they carry 90% of the car's weight, the game starts passing the rest
  straight to the tyres. You keep the grip and don't need extreme springs to hold the car up.
- Drag rises by a further half between 230 and 260 mph, which caps top speeds.

## Slipstream

You need another car ahead doing **at least 40 mph**. Its wake is a box 5 car widths wide that fades towards its edges.

| Speed of the car ahead | Full effect up to | Gone by |
|---|---|---|
| 40 mph | 6 m | 30 m |
| 150 mph and up | 9 m | 60 m |

What's left for the car **behind**, right in the wake:

| | Behind a car without downforce | Behind one making 1,000 kg |
|---|---|---|
| Drag | 93% | **72%** |
| Front downforce | 93% | **47%** |
| Rear downforce | 97% | **61%** |

- Race cars with big wings give the best tow and the worst dirty air. You lose more at the front, so expect
  **understeer when following closely**.
- The car **in front** gains too: 4% less drag, but also 5% less rear downforce.

## Engine, gearbox and damage

- **The rev limiter** cuts the throttle for 0.04 s each time. With full damage on, revving about 150 rpm past it wears the
  engine by 30% a second; from 30% worn it starts to misfire.
- A worn engine drops to about half its torque at worst. An AI car's never drops below a third.
- **Turbo lag is real:** the turbo stores energy from the engine's power, so it builds slower from low revs. Letting go of
  the throttle dumps it.
- The automatic gearbox won't change up while the driven wheels spin by more than 10% past their best.

## Crashes and damage

- **Every hit between cars has a bounce of 0.1:** they part at a tenth of the speed they met at.
- **The lighter car is pushed away further** and gets more speed from it.
- **Hits spin cars less than they should:** 65% of the spin and 55% of the pitch and roll, against cars and walls alike.
- **Tyre walls push back like springs.** Their damping slows you but never throws you back.
- **Cones and signs sleep** until something hits them, and again after two seconds of lying still.
- **What breaks depends on where you are hit,** how hard, and some luck:

| Hit | Can cost you |
|---|---|
| Front | straight steering, front downforce |
| Middle | quick gear changes, low drag |
| Rear | rear downforce |
| At a wheel | its brakes and damping, and tyre wear |
| Where the engine is, front or rear | power, and the clutch |

- **AI cars** never get bent steering, more drag, or weaker brakes or downforce. The rest can break.

## What to try in tuning

What every upgrade and slider changes, with numbers: [tuning-guide.md](tuning-guide.md).

| You want | Look at |
|---|---|
| Less understeer | softer front bar or springs, stiffer rear bar, a little more front negative camber |
| Less oversteer on power | softer rear bar or springs, a gentler differential on acceleration |
| A steadier car in fast corners | more rear downforce; at half the speed it does only a quarter as much |
| Tyres that last | stay below about 260 °F, avoid long slides, slightly higher pressure |
| Better hot pressures | aim for 30-35 psi hot, not cold |
| Shorter braking | full pedal, brake upgrades; with ABS off, brake pressure at 34%, measured as the best on most cars |

The numbers behind this table are in the tuning guide, measured on a test track. There are no lap times yet.

## For developers

| Topic | File in `src/physics/` |
|---|---|
| Order of everything in a frame | `step.cpp` (start here): 239 steps a second, so four per frame at 60 fps |
| Tyre force; heat, wear, pressure, grip | `tyre_force.cpp`; `tyre_heat.cpp` |
| Compound curves | `tyre_tables.cpp`, database tables `List_TireCompound`, `List_TireFrictionCurve` |
| Hidden grip factor, spin limit, parked cars | `forces.cpp` (`wheel_force`, `yaw_limit`, `parked`) |
| Suspension; aerodynamics; slipstream | `suspension.cpp`; `aero.cpp`; `drafting.cpp` |
| Steering; a wheel's force feedback | `steering.cpp`, inner and outer wheel in `state.cpp`; `force_feedback.cpp` |
| Aids; brakes, engine, differentials | `assists.cpp`; `drivetrain.cpp` |
| Collisions; damage | `impact.cpp`, `touch.cpp`, `walls.cpp`; `damage.cpp` |
| Rollover help, limiter, turbo; judder and wind | `controls.cpp`; `chance.cpp` |
| Every setting by its official name | `settings.h`, values in `Media/physics/PhysicsSettings.ini` |
| Surfaces | `Media/physics/surfaceTypes.xml` |
| All the game's handling files, and how to change them | [settings-files.md](settings-files.md) |
