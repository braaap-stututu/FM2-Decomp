# FM2 decomp: status

Last updated 2026-12-04, evening (Steam Deck). All addresses TU4. "Checked" means "agreed with the original on the calls
that happened", nothing more. The plan is [decomp-plan.md](decomp-plan.md); the background is
[decomp-research.md](decomp-research.md).

## Start here (next session)

**Resumed 21 Dec 2026 21:30.**
- **Setting a car up is readable (22 Dec 21:40):** car_data.h (what 825B5558 loads, by its columns' names), tuning.cpp, setup.cpp,
  setup_body.cpp, setup_engine.cpp, setup_wheels.cpp, tyre_tables.cpp (8266E598). Checked on `cevent`, which sets up 26 cars, with
  `~/fm2-round-state/setuproute.sh <tag> <altered states> <function list> <route>` (`ROUTES_FUZZ_ALL=1`: altered states on menu
  routes): the parts and the whole (826584A8) agree but for fourth lanes; 82658358 (a retune) once, on race, before the body was
  added. Race-now routes only reach the player's 82658358. Full-speed build: 59.34 m/s over 4 races (ok).
  [tuning-guide.md](tuning-guide.md) says it in plain words. `RearToqueSplit` in the database is the front's share.
- **How hard a car can brake, corner and accelerate; shapes; the wall search; the frame (22 Dec 23:45):** performance.cpp (82660BC8,
  826609F0, 82661148, 82667610, 82660780 and helpers; the set-up uses them), shapes.cpp (8265E130, 826700B0), 8266F718 in walls.cpp:
  0 wrong on cevent (`pf1`, `st7`), hd2c3, crace and hd5 (`_p1`), altered states included (20,000 on cevent). 82674A78 in world.cpp
  and the whole set-up with these parts: every logged difference is a fourth lane. Springy walls (8266F8F8) ran 721 times
  more, also only fourth lanes. ranges.py notes sides only for calls with no difference at all, so it shows springy walls' push as
  never run; it did (each call told of a hit, which comes after it). Which of its two limits (the damper and friction stopping the
  body within the step) were reached isn't known. **Not reached by any route:** 82674A78's frame too short to count, and its limits.
  Full-speed readable build with all of it (23 Dec 00:20): 59.44 m/s over 4 races (59.38-59.53), 116.6 fps against plain's 114.5 (3 runs each).
- **Placing a car and searching the track (23 Dec):** placing.cpp (as new 82666E30, 82671BD0; put down 82669BD0; snapshots 8265B730,
  8265B840), track.cpp (826597A0, 82659210, 82659008; the ground at a point 82658848, 82574FD8, 82574F58), 82661050 (the
  acceleration rating: the mean from 20 to 80 mph). On cevent, crace (`pl1`), hd2c3 and hd5 (`_p2`): only fourth lanes differ; one altered
  state of 82658848 differs, where the changed list runs over the game's own frame. No checked call saved a snapshot (8265B730),
  loaded one with who steps it, or put down a car never turned. For the two put-down conditions ranges.py has no record, as
  82669BD0 always differs in fourth lanes.
- **Handling, replicated (23 Dec, `handrep-23dec`, `-b`):** 16 interleaved races each: readable 59.374 m/s (sd 0.18), plain 59.357 (sd 0.27),
  difference +0.02, p 0.84, 95% CI -0.15..+0.18. (After 6 each it was -0.13, p 0.21, so 10 more each were run.) Single races of the
  same build differ by up to 1 m/s: plain had one of 58.61.
- **The proving ground (23 Dec, proving.cpp, `tools/decomp/deck/proving.py`, `~/fm2-round-state/proving/`):** `FM2_PROVING=<tests>`: copies each car
  of the race to spare memory, refits it, drives it on flat tarmac. tuning-guide.md's numbers come from it (c1 c3 c5 c8 c9: 40 cars; r1 r3 r5: race
  parts). After a step the wheels must come down (car_meets_triangles) before the search for the ground: without it wheels leave the ground and every
  number is wrong (the first runs). It is off without the variable.
- **AI drivers (23 Dec, ai.h, ai_skill.cpp, ai_speed.cpp; [ai-guide.md](ai-guide.md)):** 16 functions, on race and hvar (`ai2`, `ai3`): 0 wrong of all
  normal calls; altered: 82490698 0.7%, 82494940 0.4% (times and counters no race has, not looked into). 82486A88, 824872C8 and 8249EC20 write more than the
  checker logs: one normal call each, the rest altered states (some 2,200, 0 wrong). `FM2_AI_LOG=1` logs decisions. The draw of handicaps always
  ends at the last. Not read: passing (824A2xxx-824A8xxx), lines, crash recovery, the start, Drivatar learning.
- **PI (23 Dec, [pi-guide.md](pi-guide.md)):** 825B7080 / 825B6D40 / 827EE658, written out in proving.cpp (`Index`), not hooked in: identical to the game's
  for 40 cars with 40 sets of parts each, and equal to `Data_Car.PerformanceIndex` for 48 stock cars. Runs: `proving/p1 p3 p5 p8 p9 career`, `pirep.py`.
- **AI engines never over 1.0 (23 Dec):** torqueScale is written by 82490A48 and 82495028 (the start state, 0.85-1) only; logged by `FM2_AI_LOG=1`.
- **AI pedals (23 Dec, [ai-guide.md](ai-guide.md)):** read from 8249F3B0, 8249E390 (not written out); measured with `FM2_AI_LOG=1` and a build with the AI's aids
  off (build/deck-tu-aids, `~/fm2-round-state/aids.sh`). Controller+0xA0 is the tyres' mean slip (was called wheelsWell).
- **AI paths (23 Dec, [ai-paths.md](ai-paths.md); `tools/decomp/mlp.py`, `aipaths.py`):** `.geo` fChiOptimal is what they follow; Level1-3 and .irt are offsets
  on it (pins of point, chi, slope a segment). Z is up in the files. New lines load from a mod folder; runs in `~/fm2-round-state/paths/`.
- **The game's handling files (23 Dec, [settings-files.md](settings-files.md)):** every PhysicsSettings name traced to its readers; edited ini, surfaceTypes and MAXData
  proven to load from a mod folder. The test track's `show` also gives wheelbase, tracks and collision balls.
- **How much is readable (23 Dec, `tools/decomp/readable_cov.py`):** of 82653D00-82678000 23,776 of 36,935 instructions, 64.4%; of what
  the routes run there 74.2%. What is left: AI, audio, events, loading, and functions no route runs (82662370, 8265BD08, 8265B980, 82660D78).
- **AI, not physics:** 8266DAF8, 8266EAA8, 8266E1F0 (CAICarStatsImp drives a car round a skidpad to learn what it can do), 8266BA38-8266CB50.
- **Good set: round 113** (22 Dec 23:30; `out/lift` = `out/lift-kept113`, `~/fm2-round-state/kept113.txt`; build/deck-tu-kept is
  built from it): the lifted code with `AfterFlushOn` and strict fp, all kept functions rechecked. 4,311 kept (17 more than round 112,
  none lost), physics 721 of 1,380, substep 207/235. Gated at 15 W: racestart 14 s, tourshot/racefreeze/raceshot ok, racefps 8,682,
  ab 114.8 (plain) against 114.0 (kept) fps, handling 59.56 m/s over 4 races (59.27-59.78). Fallback: round 112 (4,294 kept).
  Don't enable functions that always fail (82389720, 82389598, 8257A710) in a clean round: they end race and race3 early.
- **The game races on the readable model (22 Dec 14:20):** `build/deck-tu-readable` (`FM2_PHYSICS_MODEL=ON`, `FM2_LIFTED=OFF`,
  `FM2_STORE_LOG=OFF`; `~/fm2-round-state/readablebuild.sh`) has src/physics/ in place of the game's functions, no checking:
  handling 59.51 m/s over 4 races (59.41-59.60), about 12,200 frames in 120 s, as round 112's kept build. In the check build
  (stores logged, slow) 8 interleaved races each gave 59.092 (model) and 59.022 (`FM2_DECOMP_OFF=1`), p 0.36: that build's own
  level is about 0.4 lower for both, so judge handling there only against its own off arm (`~/fm2-round-state/handrep-22dec/`).
- **What is readable, measured in instructions (22 Dec 19:40): handling, collisions, walls and damage.** Of 82658000-82678000: 15,599 of 32,664,
  47.8%; of what the routes run in it: 15,152 of 27,077, 56.0%. A frame of the world is 82673CB0 (world.cpp). What is left there is loading, upgrades,
  shapes (each body's virtual +0x28), the search for triangles near a body (the start of 8266F718) and small getters.
- **All of it at full speed (22 Dec 20:10, build/deck-tu-readable):** 4 races 59.29 m/s (58.99-59.65; ok), `ab.sh 3` 115.3 fps (117.1, 111.9,
  117.0) against plain 115.2 (115.4, 114.1, 116.0).
- **Collisions (22 Dec, `_h1`-`_h7` on hd5, hd2c3, race7, crace):** impact.cpp (two bodies), touch.cpp (where they touch), walls.cpp (the
  track), damage.cpp, world.cpp (loose things; the frame). No normal call differs but in vectors' unused fourth lanes, which
  `tools/decomp/lanes.py` tells from fields. Springy walls (8266F8F8) ran on one route once (`_h6`, 2,657 calls).
  Altered states found the friction limit wrong (it goes by the heavier body); crace found the flush-mode bug below.
- **Flush mode:** the compiler moved vector arithmetic across the switch that flushes denormals (dragNow endless for cars almost standing
  still). `AfterFlushOn` in lift_vmx.h stops it in the model's build. The lifted code has it since round 113.
- **[handling-guide.md](handling-guide.md)** says it in plain words, with values read from running races (`~/fm2-round-state/guide/`).
- **Handling, replicated (21 Dec; `~/fm2-round-state/handrep-21dec/`, `run.sh`, `stats.py`):** 8 interleaved races per
  arm, field mean speed over race clock 34-76 s, exact permutation tests:

  | arm | mean m/s | sd | range |
  |---|---|---|---|
  | plain | 59.37 | 0.09 | 59.20-59.49 |
  | round 109 | 59.51 | 0.18 | 59.23-59.84 |
  | base (kept104 & kept109, 4,246 fns) | 59.32 | 0.16 | 59.04-59.51 |
  | base + 8265EDB8 (aero) | 59.36 | 0.19 | 59.07-59.57 |

  Round 109 - plain +0.14 (p 0.06, 95% CI -0.01..+0.29); aero - base +0.04 (p 0.64, CI -0.15..+0.23). So no slowdown:
  anything slower than plain by more than about 0.01 m/s is outside that interval. What it can't rule out is a small
  difference the other way, or one the field's mean speed doesn't show.
- **Withdrawn:** the 21 Dec handoff's "round 109 suspect, 8265EDB8 is culprit 1, more in the other quarters". It
  compared single races with a band from the first 4 plain runs (59.49-59.57); 17 plain runs span 59.20-59.57. No
  function is implicated, and the leftover-stack-lane explanation had nothing to explain. `handgate.sh` now judges the
  mean of 4 or more runs.
- **The readable model, `src/physics/` (started 22 Dec; README there):** the handling functions as plain C++ with named
  fields, in place of the game's in a check build of its own (build/deck-tu-model, `~/fm2-round-state/modelbuild.sh`;
  `modelcheck.sh <tag> <route>...` runs it, `tools/decomp/ranges.py` says what the runs didn't reach). Written: all the
  forces (gravity, aero, anti-roll, suspension, tyres, yaw limit, holding a parked car), tyre heat and tables, engine,
  clutch, brakes, two-wheel-drive differential, assists, integration, and the substep and frame around them.
  - **Checked (22 Dec): the whole frame of a car (8266B7C0, all its substeps) and every function in it agree bit
    for bit** on AI races, player races, damage and wear without assists, and a winged car (`_m8`, `_m9`; `_m10` is the
    last run). One word is left out of the comparison (`FM2_LIFT_UNUSED`): car+0xE8C, the acceleration's unused fourth
    lane, which is stack leftovers in the game too.
  - **Altered-state checks (22 Dec; `FM2_LIFT_FUZZ=<n>`, lift.cpp `FuzzRun`; `~/fm2-round-state/fuzz.sh <tag> <route>...`):**
    agreeing on a route covers only what happened on it, and the rollover help, limiter, misfires, nitrous and
    supercharger ran on every substep without once having anything to do. So after a check that agrees, n more follow
    with a few of the values the function read changed, both versions run on that; changes that reach new code are kept
    and built on; a run that doesn't end is stopped after 2 s. **24.3 million over four routes (`_f8`): 782 of 808 sides
    of conditions, clamps and ramps taken and agreed.** What differs is states the game can't be in (`altered.py` lists
    them): car+0xFD8 past 2 (the game reads a variable it never set), surfaces that don't exist, overflow; and events
    made on the game's heap, which other threads change between the two runs.
  - It found these in the model: a manual gearbox's pending change was dropped at the next frame (826602A0), an empty
    tank was -0 (8265D5D8), and a few comparisons that treated NaN the other way.
  - The check of the frame runs with `FM2_LIFT_STACK_NOTE=1`: reading stack the game had written is a note there, not a
    difference; the results are compared all the same.
  - The check was tested with seven deliberate mistakes: four caught, down to one rounding; one changed nothing (`to` is `from`);
    two sat in ranges no sampled call reached (slow wheels). The sampling over the whole race and `ranges.py` came of it.
  - **The search for the ground once a frame (82664CB0, contact.cpp) is in it too** (`_f9`, 22 Dec, hd5 and race): 15,063
    normal checks and 241,008 altered states, none different.
  - **Steering with a racing wheel (82669268, steering.cpp)** is written and checked, both ways (WheelMapping, the older
    SteeringWheelFilter): 82669840 agreed on 335,712 altered states (`_g4`, hd5 and race, 22 Dec 12:21). No route has a wheel, so the
    states start from one: `FM2_LIFT_FUZZ_FROM` (lift.cpp), `~/fm2-round-state/fuzzwheel.sh`. That found a mistake no route
    could: held right over as the speed rises, the wheels stay where they are; the model had put them straight.
  - Also in it now: the angle the tyres grip best at by speed (82666880), the brakes' share by speed (82667AF0), the
    throttle that neither pulls nor brakes (826600B0): 0 wrong. `_g4`: 858 of 890 sides taken; 86 of 14.9 M altered states
    differ, all in functions that call others or on states no car is in as far as looked at.
  - **The game's own names** for the settings (settings.h) and the car's data (in brackets in car.h; `tools/decomp/dbnames.py`).
  - **The helpers (22 Dec 13:02, `_g5`-`_g7`, hd5 71 of 71 and race 68 of 68 clean):** rotation.cpp (rotations, the inertia in world
    axes), state.cpp (Ackermann steering 8265F6E8), ground.cpp (bumps, smooth normals, distance to a triangle). `_g7` also
    starts from nitrous, a supercharger, the limiter, a downshift and an empty tank: 895 of 918 sides, 1,024 of 16.4 M altered
    states differ. Those looked at: a surface number that doesn't exist (w+0x120), overflow or rounding in `dragNow`, the event heap.
    Without a check of their own: 825741C0, 825734C0.
  - **Slipstream (drafting.cpp) and a racing wheel's force feedback (force_feedback.cpp, 82663DF0, called TireAeroHack in older
    notes)**: `_g8`, `_g10` (hd5 74 of 74, race 72 of 72 clean; 980 of 1,008 sides). The two altered states of 67,104 that differ have a
    surface number that doesn't exist.
  - `~/fm2-round-state/samecode.sh <old src/physics>`: whether an edit of names or comments leaves the machine code as it was.
  - **The rest of the handling** (`_g11`, race 78 of 78 and hd5 79 of 79 clean, 982 of 1,012 sides; `_g12`): solve.cpp (the 4x4 solver 82572AF8,
    tan, atan, atan2) and events.cpp (82674DE0, 82666FE0: CGearShiftEvent, COpenBlowOffValveEvent). A full-speed build of it
    all races at 59.44 m/s (4 races, 59.14-59.59).
- **Stale failures:** the ledger drops evidence when a function's own body changes, not when a callee's does. On 21 Dec
  82665208, 82664CB0, 82667050, 82668280, 8266B6D8 and 8266B7C0 (the whole substep), all listed as differing, traced
  clean. `LEDGER_FORGET` takes `ADDR=N` to forget one function's archives up to check-beforeN.
- **Corrected C (`tools/decomp/cfix/`):** replaces Ghidra's C for a function before lifting; checked like the rest.
- **Round 111** (lift-all67, 22 Dec 09:25): physics 715, substep 205/235, racestart/freeze/shot/fps/ab gates ok, but **not
  accepted** (no handling races): altered-state checks, now run on the lifted functions too, showed 82239C08 wrong. It
  counts to 2 and Ghidra typed it bool; no route reaches 2, so it had been kept. 8265FC00 took the other side of an
  fsel for NaN. Still differing, each rarely, causes not traced: 8265EDB8 (47 of 2,920; most logged ones a denormal
  against -0), 824780D8, 826660C8, 8238B660, 826688D0, 8266AA18, 82663DF0, 8242DAC8, 82669FB0, 8265F878.
- **Round 112** (lift-all68 with both fixed, 22 Dec): **accepted**. 82239C08 (448 altered states) and 8265FC00 (80): none
  wrong. One route pass, so 8265EDB8, 8266AA18, 8242DAC8 and 82669FB0 had no altered states this time: unresolved, not
  cleared. Nine functions left the kept set against 111. Eight only lost their evidence (new text for the fsel fix, no
  check or not every branch again yet, none wrong): 82378638, 82530FE0, 82531030, 82531080, 825310D0, 825783E8, 82655B00
  (last reached by round 99's routes) and 82666880. 82263F40 had one check abandoned ("spinning", a memory release).
- **Retest (22 Dec 13:23, `~/fm2-round-state/retest113.sh`, tag `_b`, so the next round's ledger counts it):** the eight functions
  round 112 dropped for lack of evidence: 0 wrong, every branch reached (82655B00 only 2 calls); keep them next round. Round 111's
  rare differences again, at 16 altered states a check: no wrong normal call but 8266B7C0's (car+0xE8C, a fourth lane nothing
  uses). The altered ones sampled: denormals against 0 (8265EDB8), a clamp of a NaN taking the other end (8266AA18, 82663DF0,
  826660C8's telemetry; functions with both fsel and fcmp, which the fsel fix leaves alone), a negative table count (8265F878), the
  event heap (82669FB0), a double's last bit (824780D8). 8238B660 (244 of 74,088) and 8257D8B0 (307 of 26,352) not explained.
- **The power cap:** a 4 W TDP cap (Steam's slider) made every speed gate fail 20-21 Dec; the user had it restored to
  15 W. Check `/sys/class/hwmon/hwmon7/power1_cap` (15000000) before trusting gates; round2.sh skips gates under 15 W.
- The user edits the repo too: pull --rebase before push.

**Run 6 (20-21 Dec 2026; physics only).** State on 21 Dec 08:00 (and the later bullets below):
- **Round 109** (gated since, see above; `out/lift-kept109`, lift-all61 with `LIFT_UNREAD_VOID=~/fm2-round-state/unread_void.txt`):
  physics 698, **substep 199/235**. Since 107: 82575A60 (a lone right product of + is an fmuls), 82480B18/82573630
  (pieces of in-memory integers read alone, raw stays raw), fsqrts single; the tyre force 826660C8 checks clean
  (0 of 170,012) but 27 of its 71 branches never ran (reversing / sliding the other way / swapped table axes).
- **Coverage, not correctness, now holds back most clean physics-step functions** (ledger, round 109): 8265DC68
  (wheel frame) misses blocks 3, 6, 8, 9, 13, 17, 19, 20 (13 = the whole path for `wheel+764 != 1`, a second
  suspension geometry; wheel+764 is set by the car setup 82656CF8 from car data: find a car that has it and add a
  route), 826633D0 blocks 5, 8, 8266AEB8 11 of 62, the tyre 826660C8 27 of 71 (reversing, the other slide direction,
  swapped table axes). 8265F878 (5 of 156,359 wrong): fmuls then fctidz (a table index); Ghidra's C loses the
  single rounding of the product, the lifted code truncates the double product.
- Round 107 (for reference) (`out/lift-kept107`, `~/fm2-round-state/kept107.txt`, lift-all57): physics **698** of
  1,380, **substep 196/235** (round 104: 664, 179). New in the substep: 82665D18 (suspension force), 8265EDB8 (aero),
  82663DF0 (TireAeroHack), 82576538, 825370F0/82572AF8 (vector results), 82572F48/82573400/82573570/82675180 (fused
  multiply-add rules), 82662E48, 826688D0, 82669840, 8266A7D0, 82664C60, 82668870, 8266B560, 824831F8. Gate it first:
  `TAG=107 INFO=out/lift-info23 tools/decomp/deck/keepgates.sh` (or a round on it) at 15 W.
- **Fused multiply-adds (21 Dec, lift-all57):** Ghidra prints fmadds/fmsubs as float arithmetic (its SubfloatFlow
  shrinks the double product), so the lifter decides: in a - b only the left product is exact (fmsubs tmp - fB; a right
  product is an fmuls), and an unmatched sum of products keeps Ghidra's nesting, each + an fmadds. Most of the step
  functions that differed had these instructions; 82575A60 (contact plane) 61% -> 11% wrong (1-ULP now).
- (Superseded by round 109.) Rounds 105 (`out/lift-kept105`, lift-all54) and 106 (`out/lift-kept106`, lift-all56:
  physics 691 of 1,380, **substep 192/235**) are **ungated**: since 21:19 on 20 Dec the Deck runs at a **4 W TDP limit**
  (hwmon7 `power1_cap`, Steam's slider), and at 4 W even the plain build never reaches its race in time, so racestart,
  racefreeze, ab and handgate all fail whatever the code. round2.sh now skips the gates under 15 W; gate 106 with
  `keepgates.sh` once the limit is back. Game jobs run under `kde-inhibit --power --screenSaver` (the screen went off
  after 30 min idle on AC: no frames).
- **Checker fixes (20 Dec):** one poison pattern for both runs of a check (s.calls is shared between threads: 8265DC68's
  and 8265EDB8's lane-3 "differences" were one call's pattern against the next's); NaN words equal in the twin compare
  (8266A7D0); 256 branches; vector results (LiftReturn::Vec). FM2_LIFT_TRACE now prints lifted/twin/real bytes, the
  store sequences and the (non-stack) read sequences from where the two runs part.
- **Lifter fixes:** Ghidra's `--x` is two negations (82665D18, the suspension force, subtracted 1.0 in its bump-stop
  branch); flush mode off before scalar floats in every function (82669840 stored a denormal force as 0; the ledger hash
  ignores these calls, so no kept function changed); vector results via `ApplyVecRetFm2` (vec128 in v1, LiftInfo 23,
  Ghidra backup `~/fm2-ghidra/FM2-before-vecrets`); raw lane bits in float arithmetic are the float (82576538);
  raw casts between sizes (std/lfd/fcfid, lfs); doubles into 4-byte pieces rounded (82662E48 lifted).
- **Verified alone (traces):** 8265DC68, 8265EDB8 (aero), 8265F878, 82665D18, 826688D0, 82669840, 8266A7D0,
  82663DF0 (TireAeroHack), 82576538, 82662E48: no wrong calls.
- **Open:** 82665208 and 82664CB0 (wheel ground contact) differ in lane 3 of the contact plane at wheel+0x90
  ((0,1,0,d): d 181.48 vs 181.50; 203 vs 1.23); every input matches the asm on paper; the read-sequence trace is next.
  8266B7C0 (substep) differs on some drive5 runs only. 8266A198 uses local_70 as value and address (not lifted).

Paused 12 Dec 2026 (00:15) before this run:

To resume:
- **Good set: round 104** (`out/lift` = `out/lift-kept104`, `~/fm2-round-state/kept104.txt`; build/deck-tu-kept is built
  from it): physics tree 664 of 1,380, **substep 179 of 235** (`stepfns.txt`; 211 lifted), every gate right (handgate in
  band, ab -1.6%). Lift set `out/lift-all53`, LiftInfo `out/lift-info22`, lifter at the last commit.
- **Rounds**: `LEDGER_FORGET=~/fm2-round-state/forget101.txt PHYS_ONLY=1 KEEP_BASE=~/fm2-round-state/kept104.txt
  ALL=out/lift-allNN TAG=105 INFO=out/lift-info22 tools/decomp/deck/round2.sh`. Run ONE round at a time: `ps` for
  round2.sh/chain scripts before launching, and stop a round by killing its whole process tree (twice a second round
  ran alongside and spoiled the evidence, rounds 99 and 103). Repeat rounds on an unchanged set now lose a little
  (stray single mismatches); rounds pay off after lifter changes. `CLEAN_SET` for contamination rechecks.
- **Next, by expected yield**: the 11 substep functions that still differ (a batch was started: `~/fm2-round-state/
  tracebatch.txt` lists each with its worst route; `tracebatch.sh` traces each alone with FM2_LIFT_TRACE; only
  8265DC68 was done: 3 differences on exB, in `traces/`); the 24 substep functions not lifted (reasons in
  out/lift-all53/reasons.tsv); the vector lane-3 garbage in 8265EDB8 (aero; a piecewise vector's stale lane);
  826688D0's ±FLT_MAX sign; 8266A198's "parse".
- **The model** is in [physics-model.md](physics-model.md); the substep's verified code: `python3 -I tools/decomp/physextract.py
  ~/fm2-round-state/stepfns.txt ~/fm2-round-state/kept104.txt out/lift-all53 out/lift-all53/reasons.tsv` -> out/physics-extract.
- **Ghidra on this Deck is modified**: decompiler patched (float ops non-associative,
  `tools/decomp/ghidra/patches/float-assoc.patch`; original `decompile.orig`), vector calling conventions in
  `ppc_64_32.cspec` (`vec_conventions.py`; original `.orig`), all call overrides re-applied with return types. Project
  backups `~/fm2-ghidra/FM2-before-*`.


**Since 8 Dec the work is physics/handling only (the user: "extract the physics/handling model"; rendering may
break).** The model as far as known is in [physics-model.md](physics-model.md): the car rigid body's fields, the
substep's order (call trace) and call tree, the suspension force (82665D18), the tyre force candidate (826660C8).
State on 11 Dec (08:00): **round 99 is the good set** (`out/lift-kept99`, `~/fm2-round-state/kept99.txt`): physics tree
671 of 1,380, **core substep 180 of 235** (211 lifted). 11 Dec: Ghidra prints fctid (round to nearest) as a (longlong)
cast like fctidz: in functions with fctid feeding fcfid the round trip is std::nearbyint (sin/cos/trig helpers: 16% wrong ->
0); (ulonglong)double under & | ^ and SUBnm of a double are its bits; physics-only rounds no longer enable functions
that already fail on unchanged code (the contaminators); LEDGER_FORGET files take upto=N. Before that (10 Dec, keep 95v,
substep 178): Since round 90: mangled names (`?$TRefCountedObject...`) renamed before
parsing; bails in functions with vector inputs (`vec_ok`), and bails that put the vector registers back (`LIFT_DIRECT`
bails + 8, `LiftVArgs`: v0-v13, v125-v127). Earlier: Lift set `out/lift-all49`, LiftInfo `out/lift-info22` (Ghidra
with all 7,574 call overrides re-applied *with return types*: `tools/decomp/callrets.py`, project before it
`~/fm2-ghidra/FM2-before-rets`). Changes of 9-10 Dec: callers of vector-result functions refused; `_local_N` wide views
read/stored as 16 bytes, and a vector read from one aliases that memory until reassigned (Ghidra hoists the read);
pieces of floats; indirect calls of different vector sets matched to their sites in order; the overrides' return
types (636 sites return a float: undeclared, Ghidra re-inferred float functions as int: the integration 8266AA18 broke);
the check treats a NaN against a NaN in the same word as equal (`FM2_LIFT_NAN_STRICT=1` restores bytes);
`ledger.py` `LEDGER_FORGET=<addresses>` drops their archived evidence. `FM2_LIFT_TRACE=<addr>` (lift.cpp) logs every
byte a failing check compared and the original's stores: how 826688D0's NaN lane was found.
**Contamination (10 Dec):** a round's checks enable every unverified function at once, and an unverified (buggy)
caller can hand a function inputs the game never makes: 82665D18 (the suspension force) was wrong on 13% of the aero
route's calls in rounds, and 0 of 16,384 with only the kept set and itself enabled. Its failures stay in the ledger.
`round2.sh CLEAN_SET=<file>` (with `LEDGER_FORGET=<same file>`) rechecks candidates with only the kept base around
them; round 97 is the first (77 physics functions wrong on under 20% of their calls). A wrong-rate that differs a lot
between routes (82665D18: aero 13%, race 0%) is the hint.
Physics-only rounds: `PHYS_ONLY=1 KEEP_BASE=<last good kept list> ALL=out/lift-allNN TAG=NN
INFO=out/lift-info20 tools/decomp/deck/round2.sh` (race routes only; keeps the base plus the physics tree).
Gates for physics: racestart, racefreeze, racefps (retried once), `handgate.sh` (the handling gate: sorted per-car
speed profile against 8 plain runs' band), ab. Screenshot gates don't decide.
Ghidra changes on 8 Dec (all needed to reproduce LiftInfo 20): the calling conventions for vector arguments
(`tools/decomp/ghidra/vec_conventions.py` into `ppc_64_32.cspec`, original kept as `.orig`), the vector call overrides
(`callsites.py --vectors`, applied), and the **decompiler patched** so float `+`/`*` aren't printed as associative
(`tools/decomp/ghidra/patches/float-assoc.patch`, built with `make ghidra_opt` and copied over
`os/linux_x86_64/decompile`; the original is `decompile.orig`). Project backups: `~/fm2-ghidra/FM2-before-*`.

Earlier state (6 Dec):

State on 6 Dec (21:00): **8,574 kept (round 70), physics tree 331 of 1,094 kept (30%; 40% of those that ran)**,
`out/lift` = `out/lift-kept70`, every gate right, `ab.sh` kept 113.4 against plain 113.4. Lifted: `out/lift-all34`
(16,421); LiftInfo `out/lift-info16` (Ghidra with the red-zone sinc; project before it `~/fm2-ghidra/FM2-before-redzone`).
Rounds run in ledger mode: `ALL=out/lift-allNN TAG=NN INFO=out/lift-info16 tools/decomp/deck/round2.sh` (state in
`~/fm2-round-state`; the round copies `lift.py` there at its start and keeps with that copy, so `lift.py` can change
during a round). Each round's every "differs" line: `out/differs_<route>.txt`, archived in `out/check-before<NN+1>/`.
A round on the same set adds a handful; the gains came from lifter changes (5-6 Dec sections).
**How rounds are spent (7 Dec, the user):** lifter changes first; a lifter change that acts only in the keep (bail
modes, logged copies) needs `keepgates.sh` (~45 min), not a round; a full round (~2 h 20 now) only when a new lift set
has many new or changed functions to check. `round2.sh` runs the second race pass once per lift set
(`~/fm2-round-state/passb_sets.txt`; `PASS_B=1` forces it, `PASS_B=0` skips it).

**Where the physics tree stands (6 Dec):** 699 lifted, 331 kept; what blocks the rest of the lifted ones is mostly
branches no check ran that a bail can't cover: a call into a function that stores (2,281 of the blocks over all
functions), an indirect call, a loop with effects.

**Next, by expected yield:**

1. **Bails past calls that store**: the undo log (`lift::UStore`) covers the function's own stores; a callee's would
   need logging in recompiled code too (every store, a cost everywhere), or a list of callees safe to run twice.
   Measure what that would add before building it (the "ok?" lines of a bail tally: 6 Dec section).
2. **Proofs into the keep** (`prove.py`, 4 Dec): proved functions need no branch coverage. Run capped (`ulimit -v
   3000000`), one function per process, outside game runs (memory: the user's OK first); extend to calls and loops.
3. **The physics functions that differ**: `out/differs_*.txt` has what each gets wrong. Left from 5-6 Dec: 8247B9D0
   (its callee's double looks like a timer: the check can't match it), 82533658 (shadow matrices, not physics),
   821E79B8 (a varargs formatter), 82676140/82575A60 (stack), the 824BCAD0 family (an untyped parameter passed on whole:
   right, but changes 9,602 bodies).
4. **Record and replay** (not started).
5. **Downforce** (6 Dec, late): both race cars (Eclipse GT 328, class 1; DB9 322, class 3: the classes' lowest PI)
   have no downforce and no wing, so the aero code ran with coefficients of 0 (163 of 310 cars have downforce). A
   coverage run with the Audi R8 LMP (car 415, class 9, 821 kg at 150 mph) ran only 4 functions the other routes
   hadn't, none in the physics tree; a check of round 70's kept set with it (2,442 functions, 183 physics) found one:
   **82743268** (physics, fused multiply-adds; 5.86 M calls right before) differs in a float's last bits in 3 of
   16,384 calls. Its file is `out/check_aero_a.tsv`, which round 71's ledger counts. The route `aero` is now in
   `routes.sh` and `round2.sh`'s races. All 13 R1 cars share the R8's aero (821 kg, 205 front/rear); R1 races fill
   the field with them. `aerowing` (first pass only): the McLaren F1 GTR (car 501, R2, a wing, 600 kg): round 70's kept
   set (2,435, 184 physics) all right but 8252BB70 (not physics, a hook's global, often raced). Wing upgrades and the
   downforce sliders (a tuned car in a profile) aren't covered yet.
6. **Watch:** a kept build that only shows in frame rate (round 67-68: a bail taken on every call, then an f1 the checks
   didn't compare) is caught only by `ab.sh`; `bisect.py raceslow`/`racedraws` find the function.

**Gates after changing the kept set (all of them; 1 Dec showed each one catching something the others passed):**
`racestart.sh` (~13 s); `bisect.py <kept exe> <empty file> <test>` with `BISECT_BASE=<kept list>` for each of
`racefreeze 40:4000` (frames at 40 s; a freeze stops near 2,800), `raceshot 32:480,640,800,710:50` (the shadow under
the player's car: 15-18 right, 80-180 a white glow), `racefps 30:120:9800` (plain ~8,900-9,500; a kept build that
skips work draws 10,000+), `tourshot <cpaint tour>:TU-career:450,240,610,360:70` (the vinyl shape: none 16, grey 33-55;
its colour drifts with frame pacing, 96-136, since the tour picks it by holding a stick); then `ab.sh 4`.
A kept build faster than plain is a bug until shown otherwise.

**Every kept set from 30 Nov (round 34) to 1 Dec 11:30 (commit 4cfd5a1, 7,181) drew car shadows as white glows**
(`825D0100`, below). Nothing checked shadows then; `raceshot` does now.

**Priority (the user, 1 Dec): physics and handling first.** Physics call tree (`tools/decomp/physics_cov.py`, from the
car, tyre, brake, physics-world and AI-car classes): 1,094 functions, 837 ran, 228 kept (21%). Choose routes and lifter
work by what they add there: driving routes with other cars, tracks, assists off, damage on, longer AI races (more
branches); the virtual calls that drop arguments; report the physics figure with the kept count each round.

Next, by expected yield (physics first; where the 1,094 physics functions are lost: never ran ~257, lifted with a
branch no check ran ~190, differ ~89, not lifted ~300 for various reasons):

1. **Single-precision rounding.** 44 of the 89 physics functions that differ have float code. XenonRecomp computes
   `fmadds` as `float(a*b + c)` in double (two roundings: double, then float); Ghidra's C writes float arithmetic,
   rounded to float at each step, and a folded `fmuls`+`fadds` looks the same as `fmadds`. Matching it needs the
   instructions behind each expression (the recompiled code has them, in order), not just Ghidra's C.
   Measured (2 Dec): of lifted float functions that differ in checks, 35% (96 of 274) contain fmadds/fmsubs/fnm*s;
   of those that pass, 14% (112 of 790). Up to ~96 functions, not all of them physics.
2. **Branches no check ran** (3,555 overall). A call before the untested branch is the usual reason a function can't
   bail to the original there (2,500 of them). Routes that drive differently help (exA/exB brake, reverse, spin);
   a speculative mode (run lifted against an overlay, fall back to the original on an unchecked branch) would cover
   the rest at a run-time cost.
3. **Float arguments of indirect calls** (82 functions still drop f-registers at a virtual call): `callsites.py` does
   integer arguments only; how the language allots float arguments next to integer ones needs settling first.
4. Round 40's vinyl colours were the stick-timing drift (see the gates), not a bug: it can be judged again.



5. **The functions that differ** overall (and Ghidra's own mistakes among them, plan Phase 2): e.g. `82596E08`
   truncates a 64-bit constant, `8277C820` is decompiled wrongly.
6. **Why `827FBCC8` crashes a check run with the stack poisoned** (any depth; its callees fill a buffer in its frame).
   Excluded for now (`CHECK_CRASHES` in `lift.py`).
7. Why nested checks deadlock a race-now load, and why checks during it stall it (worked around: `FM2_LIFT_NESTED=0`,
   `FM2_LIFT_CHECK_DELAY=40`).

**Before a new check round:** `out/lift` holds the kept set; `build/deck-tu-lift` and `build/deck-tu-kept` both
compile whatever is in `out/lift`. Swap the full set in first (`rm -rf out/lift && cp -a out/lift-all14 out/lift && touch out/lift/*.cpp`: cp -a keeps
old times, and ninja then skips them), build `build/deck-tu-lift`, `routes.sh check _a` and `_b`, `lift.py --keep` (README), then rebuild the kept build.
A check build stalls about 50 s on the title screen (frames stop near 260 until ~60 s): that is normal, it was the
same on 29 Nov.

After changing the kept set: rebuild `build/deck-tu-kept`, run `tools/decomp/deck/racestart.sh` (should be ~13 s) and
`tools/decomp/deck/ab.sh 4 build/deck-tu-kept/fm2.exe build/deck-tu/fm2.exe` (~32 min, the game on screen; nothing
else running, the Deck shares 15 W between CPU and GPU). A new symptom: bisect it (`tools/decomp/deck/bisect.py`),
profile it (`profile.sh`, `profile_cmp.py`); README "On the Steam Deck".

Local state the repository doesn't hold (never committed: the game's code): `out/lift` = `out/lift-kept46` (the 7,767
kept), `out/lift-kept41`/`43`/`44`/`45` (7,697 / 7,734 / 7,759 / 7,762), `out/lift-kept39d` (7,649, before the vector
rules: has the 8 latent vector-argument bugs), `out/lift-all14` (all 15,315 lifted: vector code, call-site overrides),
`out/lift-all12` (14,620), `out/lift-info10` (LiftInfo for the 18,774 functions the routes ran, the 949 with overrides
decompiled again), `out/check_*` and `out/check-before<round>/` (each round's runs), `out/decomp/` (symbols, livein,
`vlivein.json`/`vliveout.json`/`vwrites.json`, `callsites.txt`), the profiles `TU-career`/`TU-career2` (backups
`~/fm2-profiles-backup`), and the Ghidra project in `~/fm2-ghidra` (call-site overrides applied; the copy before them:
`~/fm2-ghidra/FM2-before-calloverrides`).

## 8-12 Dec: the physics extraction (run 4)

The user's goal from 8 Dec: extract FM2's physics/handling model. What came of it:
- **The model**, in [physics-model.md](physics-model.md): the car rigid body; four wheel structs at car+0x11D0 (0x3C0
  apart); the call trace's substep (8 cars x 6 substeps in that slow build's frame; 239 Hz, so four at 60 fps) and its call tree; the suspension force
  (82665D18), tyre force (826660C8), aerodynamics (8265EDB8), engine (8265F948), integration (8266AA18); the gamedb rows
  behind them (suspension rows x `CurbWeight`; aero values = kgf at 150 mph x g / (100 x 67.056^2), exact on two cars).
- **Verified code**: substep 154 -> 180 of 235 functions (round 99), physics tree 631 -> 671 of 1,380 (`CCarDynamics`
  added to its roots). `tools/decomp/physextract.py` writes the substep's lifted code and an index to out/physics-extract.
- **Lifter fixes** (each in lift.py with its example): unassigned stack locals from guest memory; vector call-site
  overrides (cspec conventions per register set) and their mapping, by order when a function has several; override
  return types (callrets.py); 128 branches; pieces of memory objects and floats; `_local_N` wide views and a vector read
  from one aliased until reassigned; 8-byte arguments passed whole; callers of vector-result functions refused;
  mangled definition names; fctid round trips rounded to nearest; (ulonglong)double under big masks as bits; vector-input
  bails and vector save/restore on bail (`LiftVArgs`); Ghidra's decompiler patched (float + and * non-associative).
- **Check fixes**: NaN against NaN in a word is equal; contamination by unverified callers (CLEAN_SET rechecks;
  failing functions no longer enabled); LEDGER_FORGET with upto=N; FM2_LIFT_TRACE; a call trace (FM2_CALLTRACE_AT).
- **Mistakes to not repeat**: twice a second round ran alongside the first (rounds 99 and 103) (a launch that survived a failed
  push; a chain killed without its child round2.sh): stop rounds by killing the whole process tree and check
  `ps` before launching; the float-bits rule first caught sin/cos's `& 1` (rounds 100-102).

## 7 Dec: logged callees (bails past calls that store), physics field names, handling trace, rounds 71-74

**Bails past calls that store** (b8b32fe). The bail tally (`reasons.tsv` now says what blocks each "not every branch
ran": round 70's ledger: call 2,254, loop 632, indirect call 242, goto 88, import 62, vector registers 29) put calls
into storing functions first. A kept function's calls before its last bail now go to **logged copies**
(`lift.py write_logged` -> `out/lift/logged_*.cpp`, `logged.h`, `logged_table.cpp`): the recompiled bodies, each store
recording what it overwrites into the undo log (`LIFT_LOGGED_*`, `lift.h`), except stores into the stack below the
lifted function's entry (`t_liftTop`), which the original's run from the start makes again. What a copy can't undo
(an import, a hook, an atomic, MMIO, setjmp, a call through a pointer to a function without a copy) throws
`LiftAbort` before it happens; `LIFT_DIRECT` bails == 4 catches it, puts back the callee-saved registers
(`LiftNonVol`) and counts it as a bail (so the 64-bail cut-off covers functions that abort often). Never logged:
raw memcpy/memset into guest memory, callee-saved vector registers (`nolog`). `LIFT_LOGGED=0` turns it off.
- Scratch keep on round 70's ledger: 8,571 -> **10,111 kept, physics 331 -> 387** (4,338 logged copies, 1,540
  functions in mode 4). A first version that left out every callee reaching an import or indirect call anywhere
  gave only +204: those are rare paths (the allocator's out-of-memory handler, a vector's growth).
- `LIFT_LOGGED_INDIRECT=1` (5fae23c): the kept function's own calls through pointers too, with logged copies of
  every loggable virtual function that ran: 10,541, physics 411 (9,518 copies). Off until the copies pass a round.
- Float arguments of overridden indirect calls are trusted now (7a6abdd; lift-all35, 16,471 lifted).
  `callsites.py` also lists bctrls with nothing set up (r3, `this`): Ghidra printed `()` there, so the function
  wasn't "overridden" (82588140); 2,843 sites in `~/fm2-round-state/callsites-r3.txt`, to apply in Ghidra
  (`ghidra.sh call_overrides`, then LiftInfo of those functions: needs the memory, outside game runs).

**Physics field names** (95806e9; the idea from shift-engine, arcanite24's FH1 reimplementation, whose reader names
the same gamedb.slt columns; only names taken). FM2's data has the same layout (`Media/DB/gamedb.slt`,
`Media/physics/PhysicsSettings.ini`). `physfields.py` reads the lifted table loaders (column name, then the store):
267 fields from 28 loaders -> `out/decomp/physfields.tsv`. The car data builder 825B5558 places them: weight
825AE888 +1184, body aero 825AEAB8 +1216, front/rear wing aero (825AF5D8/825AF108) +1392/+1472, brakes 825AF748
+1552, differential 825B0E70 +2056; springs, anti-roll bars and tyres go to another struct (r29, not mapped yet).
`physreaders.py` lists the physics functions reading them: differential setup 82654C58 (kept), aero/wing setup
826545F0 ("piece of int"), brakes/ABS 82656750, tuning sliders 82658028, a block copy 82750DE0 ("too big");
82663DF0 (TireAeroHack*), 82673CB0 (reads the rear downforce; "more than 64 branches").
- Race-now can't tune: Arcade cars are stock, so the wing sliders stay at `DefaultTuneSlider`; the slider code
  (82658028) runs and is lifted, other values only change data.

**Round 72's hang** (38120cf): every gate failed, race start None. A thread dump (`fm2ctl.py threads`) showed
"interrupt lock owner: thread 7": a logged copy took the global interrupt lock (`PPC_MSR_CHANGED`) and then aborted,
so the lock was never released. Logged copies now abort *at* `PPC_MSR_CHANGED` (before taking it), `LiftNonVol` puts
back msr too, and `LiftRun` (the FM2_LIFT_ENABLE path) catches `LiftAbort`. `keepgates.sh` (new): a round's end
without its checks (keep from the ledger as it stands, kept build, gates, ab). 72b: **10,114 kept, physics 387**,
every gate right, ab 111.6/114.0. Round 73 (same set): 10,113: the set had nothing left to give.

**Logged indirect calls on by default** (cebba93): keep 74i (round 73's ledger, `LIFT_LOGGED_INDIRECT=1`): **10,544
kept, physics 411 of 1,094 (49% of the 837 that ran)**, every gate right, racefps 8,347 frames, ab kept 115.0 against
plain 116.3. (The option acts only in the keep: a full lift with it is identical.) `out/lift-kept74i`.

**Handling trace** (`tools/decomp/deck/handtrace.py`, 3172f59): the race cars' dynamics are
`TRefCountedObject<CCarDynamics>` objects (vtable 82122370; CCar 8200311C holds no moving state): `find` lists them
(8 in race=0), `track` samples race clock +0xF38, position +0x10 (x y z), velocity +0x50 (x y z) through `fm2ctl.py`
(a copy of the state follows at +0xEA0), `compare` pairs two runs' cars. Races aren't deterministic: two plain runs
drifted up to 840 m apart within 45 s, so the gate is the field's mean speed over a common clock window: race clock
34-76 s, **plain 59.49-59.57 m/s (4 runs; later runs widened it to 59.20-59.57), kept 74i 59.39-59.50 (3 runs)**: overlapping (kept maybe 0.1% lower).
Traces: `~/fm2-round-state/handtrace/`.

**R1 / downforce**: the aero route (class 9, car 415, R1) runs 15,748 functions, 4 of them on no other route, none in
the physics tree: downforce code is shared by every car (the values differ), so it was already covered.

**Why the physics functions that ran aren't kept** (74i, 450 of 837): differs 138 (memory 89, big 22, escaped 14,
return 9), not lifted 137 (a long tail: imports 14, register input 12, piece of int 7, >64 branches 5, vector
results 9...), not every branch ran 109, never checked 23. Rare memory differences are often at globals other
threads tick (829FFF2B: ~10 unrelated functions differ there, off by one). `LIFT_RACY_OK=<file>` (trial, off): 22
physics functions whose every difference was at an address 5+ functions differ at (keep 74r, +8): racefps BAD 3
times (15,400 frames: skipped work) in sets with 824BCBC0 824F2510 82521628 82577090, ok twice with all four:
intermittent, so not all races. Not adopted.

**Ghidra: callsites-r3 applied** (2,843 sites, 0 failed; project before it `~/fm2-ghidra/FM2-before-r3overrides`),
LiftInfo `out/lift-info17` (2 min), `lift-all36`: 16,480 lifted (+9; "call drops an argument" 353 -> 341; physics
lifted 700 as before). Round 74 on it.

## 6 Dec: bails past calls, loops and stores; a bail cut-off; f1 the checks didn't compare; rounds 63-70

**More kept functions bail at a branch no check ran** (`bail_unchecked`, `LIFT_DIRECT` in `lift.h`). Before, a bail
needed nothing visible before it. Now also allowed before it, each measured on the same ledger:
- stores into the function's own frame and the caller's r3-r10 save slots (036ebf9);
- calls into functions whose recompiled code stores nothing outside its own frame (`storeless()`, 2,503), with r0-r12
  and f0-f13 put back before the original runs (`LiftArgs`, bails == 2): 8,119 -> 8,284, physics 283 -> 298;
- loops, where the whole function has no effect but registers (dcc2460): -> 8,373, physics 306;
- stores, through an undo log (`lift::UStore` records what it overwrites, a bail puts it back; bails == 3; 7407bc2,
  only the stores before the last bail since 08664a6): -> 8,570, physics 329. Vector stores, stvlx/stvrx and dcbz now
  count as effects (they didn't).
What's left blocking bails: calls into functions that store (2,281 of the blocks), indirect calls, loops with effects.

**Round 67's kept build was 8% slower than plain** (ab twice; the profile showed nothing of its own). `bisect.py
raceslow <t0>:<t1>:<frames>` (new, bad when fewer frames; through `FM2_LIFT_ENABLE` every call goes by LiftRun, so
calibrate: round 65's part 9,360 frames from 30 to 120 s, with the 285 new 8,860) found functions that bail on nearly
every call in the race: 824E8E08 walks a list and bails at its end, a branch the checks never saw because they stop
at 1,024 calls a run. A function that has bailed 64 times now runs as the original (cc0fd93): round 67's set then
drew 8,772/9,031 frames against plain 9,058/8,912.

**Counted reinterpretations** (6a477e2): 82675708 (3.1 M calls, always wrong) has one fcfid, matched by
`(float)(longlong)(int)uVar3`; its `(float)param_r3[1..4]` are `lfs` of floats through Ghidra's `int *`. Where the casts
that aren't plain 4-byte memory reads add up to the original's fcfid count, those memory reads' casts are bit_casts.

**The slowdown wasn't (only) bailing: rendering.** Round 68 (with the cut-off) still ran 7% slower in `ab.sh`, though
from launch to 120 s it kept up: the kept build fell behind from ~75 s into the race, and perf showed no function of its
own costing more (the game's code took fewer samples). The renderer's log did: 2,100-2,600 draws a frame late in the
race against ~1,700 in plain, GPU-bound. `bisect.py racedraws <t>:<most>` (new: the last renderer lines' draws by <t>
s; round 65's part 1,864, with the 296 new 2,454) found **82574570**: Ghidra's C is void, the original leaves the
maximum it finds in f1, its callers read f1, and checks never compared f1 for a function that doesn't return a float
(`LiftStats::outs` left f1 to the return kind). Now they do (3af3761; 31 lifted, 24 of them kept, start over), and r3
where a function returns a float (efe0789, 2). Round 69: 8,573 kept, physics 331, **ab 114.2 against plain 113.9**.
The gates check a race's first ~40 s; this showed later, and only in frame rate: `ab.sh` is the gate that caught it.

Rounds: 63 (`lift-all31`) 8,119, physics 283, good; 64 same, with the save-slot poison: flat (2 functions newly caught,
neither kept); 65 8,285 / 298, good; 66 8,373, good; 67 8,569 / 329 and 68 (`lift-all32`) 8,580 / 332:
slow (above); 69 (`lift-all33`) **8,573 / 331, good** (`out/lift-kept69`); 70 (`lift-all34`).

## 5 Dec: the red-zone stores, Ghidra's casts, 8-byte stack slots, rounds 59-63

**Red-zone stores** (`vmx128.py`/`.sinc`, 22e9684 + d1edc23): `lvlx`/`lvrx` (and the 128 forms) are now pcodeops of
(the address's low 4 bits, `*:16 (ea & ~0xf)`): the read is visible, so Ghidra keeps the stores filling those 16 bytes
and builds the vector from them (`auVar._8_4_ = local_10; lvlx(8, auVar)`). Reading 16 bytes from EA instead (the
first try) reached stack slots the original only writes later, which the check calls a dropped store (82676140).
Passing the address itself kept the stores dead (Ghidra doesn't follow a stack pointer through the pcodeop's input).
`lift.py`: `lift::vmx::LvlxA`/`LvrxA`, assignments to pieces of vectors, stack variables and integers (12-byte pieces
from stack arrays), `HASH:` vector temporaries, `in_stack_` arrays. 82572C00 (2.2 M calls, always wrong): right in
every call since. Ghidra project before it: `~/fm2-ghidra/FM2-before-redzone`. LiftInfo `out/lift-info16`.

**`check.sh` keeps every "differs" line** (`out/differs_<route>.txt`, archived with the check files): what the
always-wrong physics functions get wrong, which found:
- **Ghidra's casts that aren't conversions** (bdc8e71): a float moved through a pointer Ghidra typed `uint *` prints
  as `(uint)fVar1` / `(float)param_r4[2]`, the same as a real conversion (82675618: `lfs`/`stfs` only, its stores came
  out 0). The cast tokens carry no p-code op (`ghidra/TokensFm2.java`), so: where the original has no `fcfid`, an
  int-to-float cast of the same size is a `bit_cast`; with no `fctiw`/`fctid`, a float-to-int one.
- **An 8-byte call result in f1** (742a67a): Ghidra's `undefined8` from an indirect call that returns a double
  (8247B9D0, `stfd f1`); taken from f1 where the original reads only f1 after its calls. 8247B9D0 still differs:
  in the low bits of its callee's double, which looks like a timer (the check can't match it).
- **Ghidra's `_uStackNN`** (the slot read or written at another size than declared): read (e55eadf) and written
  (e826d67) at the size of the value (824BCA20: r6 stored whole, read back as 4 bytes, top half zero).
- Passing an untyped parameter on as its whole 64-bit register (824BCAD0 hands r6/r7 to 824BCA20) would be right,
  but changes 9,602 bodies; not done.

**Rounds 61 and 62 kept builds crashed at boot** (race start None, every gate dead): heap corruption, found by
`bisect.py racestart` in 9 runs: **824481B0** stores `_uStack00000018` (8 bytes, `std r4,24(r1)`) as 4 and, since
e55eadf, read it back as 8: the low word was whatever an earlier call left. Every check passed on that earlier call's
word, so the checks now poison the caller's r3-r10 save slots, sp+0x10..0x4F (f4a6383, `FM2_LIFT_POISON_SAVE=0`
turns it off). Also: round 61's keep ran `lift.py` as changed during the round; `round2.sh` now copies the lifter
into the state folder at the start (`LIFT_ROOT`).

Rounds: 59 (`lift-all26`) 8,092, physics 280; 60 (`lift-all27`) **8,097**, physics 280, every gate right (the last
good kept set: `out/lift-kept60`, `~/fm2-round-state/kept60.txt`); 61, 62: crashed (above); 63 (`lift-all31`).

## 4 Dec: faster verification (ledger, unverified-only checks, overlay), proofs, the read-back fix, rounds 54-58

**Vector arguments** (`ghidra/ApplyVecParamsFm2.java`, `ghidra.sh vec_params`): the 401 functions that read a vector
register first (`vlivein.json`) get it as a parameter (`param_vN` in Ghidra's `vs(N+32)` below 32); `lift.py` loads it
from `ctx.vN` at entry and a caller stores its argument with `lift::VSet`. 16,355 lifted (+66, -9), physics lifted 690.
Ghidra project before it: `~/fm2-ghidra/FM2-before-vecparams`; LiftInfo `out/lift-info14`.

**The ledger** (`tools/decomp/ledger.py`): every check line of a function for as long as its lifted body and its
`LiftStats` terms (return kind, branches, registers compared after the call) are unchanged, over every round since 39
(`~/fm2-round-state/ledger_rounds.txt`: `set:glob` pairs; `round2.sh` appends each round). It replaces the rounds window and `LIFT_STALE`: evidence of
unchanged code never expires. `lift.py --keep out/ledger.tsv` reads it like one check file.

**Unverified-only checks** (`tools/decomp/deck/unverified.py`, `FM2_LIFT_ENABLE`): a round enables only the lifted
functions the ledger hasn't verified (~8,800 of 16,357), and the second pass runs the 12 race routes only (the menu
routes are scripted: a second pass repeats the first). Race routes check 1.4-2x the calls in the same time (`race`
3.8 M -> 7.6 M), and a round takes ~3 h 20 min instead of ~4 h 30. The round script is `tools/decomp/deck/round2.sh`
(the steps as README's, with the ledger before the keep).

**The overlay** (`lift.cpp`, `ShadowOverlay`): a check's private memory, 4 KB pages with a written-bit per byte, in place
of an `unordered_map` of bytes (7.4% of a check run's samples, the largest single cost; `Fm2ShadowLoad` another 4.4%).

**Proofs** (`tools/decomp/prove.py`, prototype): clang -O2 IR of the lifted function and of the recompiled original
(both built without `FM2_STORE_LOG`; the lifted ones made non-static, noinline), executed symbolically over every path
(no loops, no calls yet) and handed to z3: memory outside the dead stack, `r3.u32`/`f1` by the return kind, and the
`outs` registers. Models the SSE control word (`ldmxcsr`: DAZ/FTZ), lane-wise vector ops, constant tables. Of the 77
physics functions without calls or loops, 16 proved, 7 differ (6 already failing checks: real bugs; `8249B7A0` passed
756 checks: unexplained), the rest IR it doesn't take yet. Two injected bugs were caught. `822A90F0` is proved though
no check ran one of its branches. **z3 used several GB on the vector functions** and Claude Code reaped the run with
the game in a check: run it capped (`ulimit -v`), one at a time, outside game runs. z3 lives in a venv
(`pip install z3-solver`). Not yet wired into the keep.

**The read-back fix** (`livein.py`): `liveout.json` (registers callers read after a call; the check compares them) is
meant to hold the callers' own reads, but the pass looked imports up with `.get(name, ALL)` on an empty dict, so any
later import call (`RtlLeaveCriticalSection`, ...) "read" every argument register: 667 functions had r4-r10 and f1-f13
compared, and a compiled replacement can't leave scratch registers as the original does. Now 0 (21,930 registers -> 6,967;
vector read-backs 943 functions -> 179). 289 functions' check terms changed (122 of them failing on "register"); in
round 57, 110 of the 117 called passed. The ledger restarts those functions' evidence.

**Gates:** the tourshot reached the Starting Grid again until round 55 (round 54's "80, ok" was that screen); with
`TITLE` it shows the vinyl editor: a white layer (134). Round 55 read 60 once (a purple layer); plain twice and kept
twice read 133-134: the colour drift. The gate retries once before failing.

Rounds: 54 (`lift-all23`): 7,862 kept, physics 263. 55 (`lift-all24`, first in ledger mode): 7,998, physics 269.
56 (same set): 7,996 (same routes again add nothing). 57 (`lift-all25`, read-back fix): 8,037, physics 271. 58 (same set):
8,035, physics 271 (tourshot 55, retry 134). All gates right; `ab.sh` kept and plain within noise every round.

## 1 Dec: thunks rechecked, a no-op that looked like an argument

- **Round 35** (check set `out/lift-all7`, all fourteen routes x 2, the thunks' new code included): 6,566 kept; race
  start 13 s; vinyl 134; `ab.sh 4`: kept 114.7, 115.7, 115.6, 115.5 (mean 115.4), plain 118.0, 117.2, 116.4, 118.0
  (mean 117.4). Kept 1.7% slower in that run, not faster; the next round's numbers (below) are even.
- **`livein.py`: `mr r8,r8` is not a read.** `8242A730` (the heap free) has one (`or r8,r8,r8`, padding or a priority
  hint), so r8 looked like an input of every function that frees memory and 53 calls "dropped" it. Self-moves are now
  no-ops. And `livein.json` now lists every function, those that read no register too: `lift.py` takes a missing one
  as reading r3-r10 (`825DF928`, whose only input was that r8, then "dropped" r3-r10 at 68 call sites). The new
  `livein.txt` went into Ghidra (`ApplyParamsFm2.java`: 33,322 functions), then LiftInfo again (`out/lift-info6`):
  14,246 lifted (was 14,113), "call drops an argument" 922 (was 1,070).
- **Round 36** (check set `out/lift-all8`, 14 routes x 2): 6,622 kept (of 9,396 that passed; 2,774 have a branch no
  route ran); race start 13 s; vinyl 134; `ab.sh 4`: kept 115.2, 110.8, 116.7, 116.3 (mean 114.8), plain 115.3,
  112.5, 115.8, 116.3 (mean 115.0); race start 13 s in all eight.
- **A career race doesn't ignore the tour's input.** It opens on a Starting Grid menu (Start Race, Load Setup, Tune
  Car, ...) over the track; the 30 Nov tour stopped there, where the throttle and START do nothing. With A on Start
  Race: the countdown, the drive, START pauses, Quit Race > Yes ("Finish Race?") gives Race Results (every car DNF),
  Continue. `cevent` now does all of that: 16,829 functions ran on it (15,303 before), 319 for the first time on any
  route (18,587 in all, `out/lift-info7`).
- **Round 37** (check set `out/lift-all9`, 14,475 lifted): 7,131 kept (of 10,212 that passed; 3,081 have a branch
  no route ran): the career race's checks passed 509 more. Race start 13 s; vinyl 135 (the shape drawn, by eye: the
  bound is the stick's timing, not exactly 134 every time). `ab.sh 4`: kept 110.0, 116.8, 105.5, 116.4, plain 116.4,
  114.3, 117.7, 117.2; again: kept 116.9, 116.7, 115.7, 114.0 (mean 115.8), plain 115.0, 114.6, 117.2, 113.6 (mean
  115.1). Two slow kept runs in the first, none in the second (round 36 had one at 110.8): watch.
- **A whole career race: `crace`** (profile `TU-career2`). Hire Driver is only on the Starting Grid menu once the
  profile has raced against free AI drivers (`Flows/CareerCircuitRace.xml`: `AIHistory`). Made once by hand: a mod
  (`Documents/fm2/mods/_hireall`, now off: a leading `_` skips it) listed every free driver; the hired J. Davis
  finished a career race 3rd; that save is `TU-career2` (backup `~/fm2-profiles-backup/TU-career2`). The route uses
  the real menu: Hire Driver, the AI races 2 laps, Race Results, the Winnings tabs (the hired driver's cut), the save,
  Quick Status. 171 functions ran for the first time (18,758 in all).
- **The check build lost the career routes' presses.** It shows the title late and loads the profile for ~35 s
  ("Saving Game Data..."); presses then were lost, and the career routes' check runs ended up in Arcade (an
  Exhibition race at Nissan Speedway) while their coverage runs, on the fast build, went to the career. New tour step
  `TITLE` (`imports_xam.cpp`): A until the game opens the profile's saves, then 35 s; nine routes start with it.
  Route limits raised. Also: `build/deck-tu` (the plain build `ab.sh` compares against) was from 28 Nov: its
  hashed-names step called `py` literally (`CMakeLists.txt`, now `${FM2_PYTHON}`); rebuilt.
- **Round 38** (`out/lift-all10`, 15 routes x 2): 6,649 kept, 540 fewer: those were checked only by round 37's
  `cevent` runs, the ones that wandered into an Exhibition race. Those checks are still valid (the code didn't change),
  so the keep went over both rounds' 58 runs, with the 145 functions whose lifted code changed between `lift-all9`
  and `lift-all10` kept out (`LIFT_STALE`, `tools/decomp/funcdiff.py`): **7,181**. Race start 13 s; vinyl 134;
  `ab.sh 4`: kept 115.8, 115.4, 117.3, 113.7 (mean 115.6), plain 117.1, 112.9, 117.0, 116.7 (mean 115.9). An
  Exhibition race route would bring the Arcade race code back into the checks.

## 3 Dec: rounding as the instructions round, checks past 1,024 calls, hooks, float and stack arguments

- **Single-precision multiply-adds** (`lift.py`, functions whose recompiled code has `fmadds`/`fmsubs`/`fnm*s`): a
  float product is `float(double(a) * double(b))` (exact in double), and a sum or difference with one product rounds
  once from double, as XenonRecomp emits `fmadds`. Then **sums of products** (dot products): `float_chains()` reads
  the recompiled fmuls/fmadds chain and its loads (parameter register + offset); a Ghidra sum whose products match
  those loads is emitted in the chain's order and rounding (Ghidra's C reassociates it): 31 functions. Changed
  functions differing on the same routes: 58 -> 49; multiply-add functions kept: 29 -> 37.
- **`FM2_LIFT_MAX_CALLS`** (`lift.cpp`): checks stopped at 1,024 calls of a function, which per-frame physics reached
  seconds into a race (95 of 213 physics functions with an unchecked branch had hit it). `routes.sh` gives race-now
  routes 16,384. Not the menu-launched races: they then crawled at 1-2 fps through the menus and never raced.
- **`lift.py --keep` with `LIFT_STALE_IN`**: stale addresses only in the older rounds' files (before, a changed
  function couldn't be kept at all until `LIFT_STALE` was dropped: round 47 kept none of the 192 it changed).
- **perf_probe's wait-loop counter** (8238D0B8) was the one hook in the calls of 50 physics functions (275 in all):
  it's a pass-through inside checks now (`FM2_SHADOW_ORIGINAL`, which must be the hook's first statement for lift.py
  to see it). Lifted 15,315 -> 15,590.
- **Float arguments of indirect calls**: a float argument takes an integer slot too (r3, f1, r5 = int, float, int at
  38 call sites; r3, f1-f3, r7 at 6), but Ghidra's convention for this language keeps the lists apart, so
  `callsites.py` gives every integer slot up to the last integer argument, then the floats: 2,811 more call sites.
  15,669 lifted.
- **Stack arguments** (`stackparams.py`, `ghidra/ApplyStackParamsFm2.java`, `ghidra.sh stack_params`): callees get
  the 32-bit stack arguments callers store (r1+0x54, ...) as parameters (439 functions; ones with 64-bit or float slots
  left out); `lift.py` stores them into the outgoing slot (`sp - frame + offset`) and reads them at entry, and lifts
  Ghidra's `in_stack_<offset>` (a slot read before written: callers that don't pass the argument) as stack memory.
  LiftInfo was run again for all 18,774 (`out/lift-info12`): 15,814 lifted (physics 659); 1,274 lifted functions'
  code changed with it.
- Rounds: 47 7,704 (the keep bug above), 48 7,749 (physics 248), 49 7,784, 50 **7,850 (physics 250)**.

## 2 Dec (day): race checks that reach the race, braking routes, rounds 43-46

- **Race-now check runs stalled on the loading screen** more the more functions the load checked (round 40: 3 of 4
  race routes raced; round 43: 1 of 6). `FM2_LIFT_CHECK_DELAY=<s>` (`lift.cpp`): a check run runs the originals only
  until then; `routes.sh` sets 40 for `--racenow` routes: every race route has raced since (7 of 7). The load's own
  functions are checked by the menu routes. (`FM2_RACENOW_WAIT=150` made it worse; reverted.)
- **Menu-launched handling routes** `exA` (Exhibition race 1, assists off, manual gears) and `exB` (race 2, assists
  off), both with rough driving; a new tour step `LT:<s>` (brake; reverse once stopped), used by both from round 46.
- Rounds (all on `lift-all14`): 43: 7,734 (physics 241); 44: 7,759 (239); 45: 7,762 (243); 46: **7,767 (245)**.
  The kept count barely moves now: what's left needs new branches (above) or lifter work.
- The vinyl test's colour drift: 82490CA8 (bisected from a lilac shape) is instruction for instruction the original;
  the plain build lands on white every time, kept builds on yellow or lilac some of the time. Bound back to 70.

## 2 Dec (night): physics first: vector code, virtual calls' arguments, handling routes

The user's priority from 1 Dec: physics and handling. `tools/decomp/physics_cov.py` measures the call tree from the
car, tyre, brake, physics-world and AI-car classes' virtuals (1,094 functions); where they were lost on 1 Dec: 257
never ran, 198 lifted with a branch no check ran, 91 "addressed local not on the stack" (vector code), 77 differ.

- **VMX (vector) code lifts** (`lift.py`, `src/decomp/lift_vmx.h`, `livein.py --vectors`). Ghidra writes vector
  registers as `undefined1[16]` and VMX instructions as helpers (`vmulfp128`, `vectorMultiplyAddFloatingPoint`,
  `vrlimi128`, `lvlx`, ...). A vector is `lift::V128` (unsigned __int128 in the recompiled code's lane order: PPC word
  0 on top), so Ghidra's `|`, `<<`, `ZEXT416`, `SUB164`, `._4_4_` are plain integer operations; each helper is
  XenonRecomp's code for that instruction (FM2: no fused multiply-add, no exact estimates), float ones setting the
  flush mode through ctx as the recompiled instruction does (and scalar float statements in such functions turning
  it off). `in_vsN` is VMX register N-32 (in_vs34 = v2), read at entry.
  - The checks compare r3-r10/f1-f13 only, not vector registers, so vector arguments and results are refused
    statically: `livein.py --vectors` writes `vlivein.json` (vector registers a function reads first), `vliveout.json`
    (ones callers read after it returns), `vwrites.json`; a call whose callee reads a vector register the original sets
    up "drops an argument" (lifted code passes none), and a function whose callers read a volatile vector register it
    writes (v0-v13, v32-v63) isn't lifted ("vector result").
  - These rules flagged 8 functions in the 7,649 kept set (calls without the vector arguments their callees read,
    82576538's vector result): latent bugs the checks couldn't see; the new lifter drops them.
- **Indirect calls' arguments**: `tools/decomp/callsites.py` matches each `bctrl` to its recompiled call and lists the
  integer arguments the original sets up (6,191 call sites, 949 functions); `ghidra/ApplyCallOverridesFm2.java`
  (`ghidra.sh call_overrides`) writes them as call-site signature overrides, and Ghidra's C then passes them. `lift.py`
  trusts the integer arguments of indirect calls in a function whose every `bctrl` has an override (its call_setup
  merges all of a function's indirect calls, so one with fewer arguments "dropped" another's). Float call sites aren't
  done (how this language allots float arguments next to integer ones isn't settled).
  - Lifted: 14,620 -> 15,315 (physics tree: 545 -> 595). "call drops an argument": 1,086 -> 431.
- **Handling options for race-now** (`main.cpp`, `zip_overlay.cpp`): `damage=N`, `wear=1`, `assists=0`; routes
  `hvar` (AI driver), `hd5`, `hd2c3` (auto-drive: player input) with them. They run almost no new functions (driving
  is saturated at function level; the 257 never-ran physics functions are Drivatar learning, AI track data and such),
  but new branches.
- **Race-now check runs often never leave the loading screen**: in round 43's first pass 1 of 6 race routes raced
  (round 39: most). Every thread in an ordinary wait (`fm2ctl threads`); not nested checks (off for these), not the
  launch delay (`FM2_RACENOW_WAIT=150` made it worse: 0 of 7), not the critical sections (a shadow run's work on the
  overlay copy). Not understood. Menu-launched races (`crace`, `cevent`, `exhib`) reach the track: the handling routes
  should move to the menus (Exhibition with the Assists pop-up), since checks of race code depend on it.
- Round 41 (19 routes, `lift-all12`, keep over rounds 39-41): **7,697 kept** (physics 235), every gate right (race start
  13 s, vinyl 134, no freeze, shadows 13, racefps 9,115, `ab.sh` kept 114.1 against plain 114.4): `out/lift-kept41`.
- Round 43 (`lift-all14`: the vector lifter and trusted overrides; keep over rounds 40, 41, 43, 192 changed functions
  stale) running.

## 1 Dec (evening): an Exhibition route, round 40

- **`exhib`**: Arcade > Exhibition, Tsukuba, C class, the Eclipse, assists, the grid, a drive, pause, Quit Race, Race
  Results, Continue (`TU-career`). Only 16 functions new to every route (18,774 in all).
- **`funcdiff.py` listed new functions as changed**: the 145 `LIFT_STALE` kept out in rounds 38c and 39 were all
  `crace`'s new functions, not changed ones. It lists only changed functions now.
- **Round 40** (`out/lift-all12`, 16 routes; keep over rounds 38-40): 7,686; see Start here, item 2. Not taken: the
  committed set stays 7,649.
- `cp -a` of a lift set into `out/lift` keeps the files' old times, so ninja may not rebuild them: touch them after
  copying (the round script does; round 39's check build was fine, its checks saw 12,721 lifted functions).

## 1 Dec (afternoon): race checks that never raced, a freeze, white shadows, a 10% "gain"

- **The race routes' check runs never reached the race** (every round since 29 Nov): `fm2ctl threads` showed every
  loader thread waiting on an event, with nested checks on. With `FM2_LIFT_NESTED=0` the check build reaches the race
  (~180 s in): 542 of the 749 race-only lifted functions checked instead of 12. `routes.sh` turns nested checks off for
  `--racenow` runs and gives them 330 s. Why nested checks deadlock that load is not known.
- **Round 39** (`out/lift-all10`; keep over rounds 37-39, 88 runs, `LIFT_STALE` for the 145 changed since round 37):
  7,659 kept. Race start and vinyl fine, but `ab.sh` showed no frames: the race froze 13 s in. `bisect.py racefreeze`
  (new) over the 536 new ones (`BISECT_BASE` = the 7,181): `8252E0F0`, a loop over 4x3 calls whose checks raced with
  other threads. `lift.py` `KEPT_BAD`.
- Then 7,658 kept, racing 11.6% faster than plain. Screenshots: every car's shadow a white glow, and the race playing
  out differently. `bisect.py raceshot` (new): not in the new functions at all, but in the 7,181 base: **`825D0100`**
  builds a 64-bit register mask from `0x8000000000000000` and passes it as an `int` (Ghidra's type): the upper half is
  lost. Its checks passed (the callee ran as the original in both runs). `lift.py` rejects "a 64-bit value passed as a
  32-bit argument" (only that function, of all lifted).
- Still 9.8% faster. `bisect.py racefps` (new, frames from 30 to 120 s): `8252BEB0`, with the step before it clearer
  for its group of 8 (`8252B4B0`..`8252C340`, the same module as `8252E0F0`): all 8 into `KEPT_BAD`. Then: **7,649**,
  every gate right, 114.3 against 115.5 fps (kept 113.8, 115.7, 111.4, 116.2; plain 113.2, 117.1, 116.7, 115.1).
- Watch: 379 kept functions had at least one raced check (36 of the 535 new); both culprits here were among them. A
  rule "raced = not kept" would drop all 379; not done, the gates found these two.

## 30 Nov (late): career routes, a vinyl editor drawing nothing, thunks

- **A career profile:** `TU-career`, a copy of TU with a career made by hand (Europe, the Golf GTi Mk2,
  Intermediate). Four routes start from it (`routes.sh` takes a profile per route): `cgarage` (My Cars' action menu
  and details, then backs out into Multiplayer > Split Screen > Create a Match), `cupgrade` (buys intake, brakes,
  tyres), `cpaint` (the vinyl editor: a shape, colour, move, size, spin, skew), `cevent` (event select, opponents,
  restrictions, track select, a career race's grid). 653 functions ran for the first time (18,268 in all); 14,127
  lifted; checks of the four routes x 2 found no crash; `--keep` over 28 runs: 6,572.
- **That kept build passed race start (13 s) and `ab.sh 4`, but its vinyl editor drew no shapes.** And it raced 6.6%
  faster than plain (125.3 against 117.5 fps; every kept round above every plain round), which no lifting explains.
  Found by eye on the `cpaint` contact sheet, confirmed against `FM2_DECOMP_OFF=1` at the same tour step, then
  `bisect.py tourshot` (new: a screenshot at the tour's first `WAIT:60`, bad when a box's mean brightness is under a
  bound; a right frame is exactly 134 every time, so the bound is 133):
  - `82384EC8` is a thunk (`b 0x82384090`); Ghidra's C is the target's body. Since today's frame scan stops at an
    unconditional `b`, it was lifted frameless: its callee's frame overwrote the two locals it returns (a texture
    descriptor's last words). `lift.py` now follows thunks to find the frame: 49 lifted functions changed, 9 of them
    kept; their checks ran the old code, so they're kept out until the next round (`LIFT_STALE=<file>`).
  - An interaction (no half bad alone) among 51, then 6: four thunks to kernel imports (`82426E38` is `b` to the
    `KeQuerySystemTime` stub). Ghidra sees an import stub as an empty function, so the thunk was lifted as
    `return param_r3;` and never called the import. `lift.py` rejects a thunk to an import (14 functions, 4 kept).
    `BISECT_BASE=<file>` keeps a set on while bisecting another, for interactions.
- After both: 6,559 kept; vinyl right (134); race start 13 s; `ab.sh 4`, no crash: kept 116.8,
  115.8, 115.8, 116.4 (mean 116.2); plain 116.2, 113.2, 116.5, 117.4 (mean 115.8); race start 13 s in all eight.
  **The 6.6% "gain" is gone: it was the broken functions skipping work.** A kept build faster than plain is a
  symptom, not a result. The 6,475 set earlier today (119.7 against 115.7 in its clean rounds) had the same thunk
  code, so its numbers are suspect too.

## 30 Nov: lifter fixes, two routes, a string-buffer bug

- **Routes `trial` and `newcareer`** (`fx/checks_routes.py`). `trial`: Time Trial with every assist off, the seven
  tuning tabs (applying the setup), HUD and audio options, a drive with manual shifting, pause, photo mode (camera,
  effects; never save: saving a photo hangs the port), finish, and the replay with telemetry. `newcareer`: creates a
  career on the career-less TU profile (region, first car, difficulty, save). Coverage: 17,615 functions ran (16,776
  on the eight routes).
- **Lifter** (`lift.py`):
  - Stack locals: once one stack local is addressed or an array, every stack local lives in guest memory (the "stack"
    class from 29 Nov: 175 of 179 changed; `LIFT_STACK_ALL=0` turns it off). Stores to `_uStackN` (a store wider than
    the declared local) go to the local's address.
  - A cast of a call's result read the restored stack pointer instead of r3 (343 lifted functions, none kept: the
    check caught every one). Calls without a known return are refused as values.
  - Indirect calls: a register is passed only if no lower argument register is missing (the ABI has no gaps).
  - Frame scan stops at `blr`, `bctr` or an unconditional branch.
  - Result: 12,673 lifted on the old routes, 13,660 now.
- **Check (`src/decomp/lift.cpp`)**: `FM2_LIFT_ENABLE` now applies in check runs too (so `bisect.py boot` works), and a
  check that takes longer than `FM2_LIFT_SLOW_MS` (1000) stops further checks of that function.
- **`824494A8` (`IOSys::CCompressedVolume::vf37`) passed all 20 check runs and hung the kept build at frame 38.**
  Ghidra writes MSVC `std::string`'s "short string? use the inline buffer" choice as `local_3c[0] = local_3c`, a store
  over the string's first four characters (the original keeps the pointer in a register). The `_stricmp` after it then
  never matches a short name; in the routes only non-matching names reached that branch, so both runs agreed. Found by
  `bisect.py racestart` over the 334 newly kept functions (17 race starts). `lift.py` now rejects the pattern (67
  functions, 9 of them otherwise kept). Lesson: a check is only as good as the inputs; a function that compares names
  needs a matching call too.
- Check round (10 routes x 2, 25.6 M calls): 10,279 functions called, 9,784 judged, 513 differed. `--keep`: 6,475 of
  9,123 passing (2,639 with a branch that never ran, 9 string-buffer).
- Kept build: race start 13 s. `ab.sh 4`, no crash: kept 114.0, 123.8, 118.6, 120.7;
  plain 115.3, 117.5, 112.9, 116.9 (mean 115.7). Kept round 1 is low because a stray `lift.py` ran during it; kept
  round 2 started its race at 26 s, so its window covered a later part of the race. Rounds 3-4 alone: kept 119.7
  against plain 115.7. Race start afterwards: kept 13 s in five runs, plain 13 s in five.

## The stack check (29 Nov, late)

`82774DA0` (a dropped ninth stack argument) passed every check because, in a twin run, a slot below the caller's frame
that the lifted code never writes still holds what the last real call left there: usually the same value. Now, in a
check, loads up to 32 KB below the checked function's entry stack pointer that miss the overlay read a pattern
(`src/decomp/lift.cpp`, `t_poison*`), the same in the lifted run and its twin, cycling 0xA7, 0x58, 0x00 per call (the
dropped flag is 0 or 0x100 and only tested against zero: a nonzero pattern alone matched it). On its own that
wasn't enough: with a zero flag the callee went down a path into `KeTlsGetValue`, and an escape isn't judged. So the
check now names the bug directly: **"stack"** = the lifted run read a slot there it never wrote, and the original's
twin run wrote it (also judged when the lifted run escapes; the twin is then run for this alone).
`FM2_LIFT_POISON=0` turns it off, `=<bytes>` sets the depth.

Result: `82774DA0` fails all 64 calls ("stack"). On the race route 167 functions get the class, most already failing
some other way (memory differences fell from 347 to 236 there). Over the 16 runs, `--keep` gives 6,181: of the 6,306
kept before, 8 now fail "stack", 6 memory, 1 too big, 16 lost branch coverage, 121 weren't called (above); 27 new.
Kept build: race start 13 s; `ab.sh 4`: kept 118.2, 118.1, 118.3, 118.4 (mean 118.3), plain 117.6, 116.2, 118.3,
119.1 (mean 117.8); no crash.

## Numbers (29 Nov, eight routes)

| | functions | notes |
|---|---|---|
| in the executable | 50,730 | `xrefs.py` |
| named (any source) | 21,528 given to Ghidra | `symbols.py`; libmatch (PGR4) not run on the Deck |
| ran on the eight routes | 16,776 | `coverage.py`; 15,743 on the first two routes |
| lifted by `lift.py` | 12,904 | 9,976 on 28 Nov; rejections below |
| called in checks | 10,224 | 8 routes x 2 runs, `FM2_DECOMP_CHECK=lift`, 18.3 M calls |
| judged at least once | 9,718 | the rest: every call raced or reached an import or a hook |
| differed at least once | 830 | by first difference: memory 473, too much written 163, escaped 102, a register a caller reads 88, return 42 |
| passed every judged call | 8,661 | |
| ... but some branch never ran | 2,311 | not kept: **the biggest limiter now** |
| ... void by Ghidra, r3 differed | 227 | 15 kept (no caller can read r3), the rest not |
| **kept** | **6,475** | 30 Nov, ten routes; 6,181 with the stack check (29 Nov, late); 6,306 before it, 6,365 before the stack-argument rule; 5,674 on 28 Nov; ~325 hand untested early branches back (`LIFT_BAIL`) |
| hand replacements (`src/decomp`) | 13 | pass (60 M calls, 27 Nov) |
| matched (byte-identical) | 0 | Track B dropped: no XDK compiler |

Routes (`tools/decomp/deck/routes.sh list`): title (menu idle), race, race3, race7 (AI races on three tracks), drive5
(auto-drive, not the game's AI), and the button tours menus, options, career (`fx/checks_routes.py`, on a copy of the
profile). What each added over title + race: menus 485 functions, career 186, race3 110, drive5 93, options 91,
race7 68.

### What the lifter changes brought (29 Nov)

| class (why it wasn't lifted on 28 Nov) | checked | passed every call | differed | kept |
|---|---|---|---|---|
| lifted on 28 Nov already | 8,234 | 7,358 | 439 | 5,896 |
| a stack local's address goes to a callee (now left to the check) | 1,225 | 788 | 278 | 289 |
| first ran on the new routes | 399 | 302 | 36 | 130 |
| "call drops an argument": virtual calls without arguments now pass the object; vtable-chain scratch registers | 231 | 135 | 43 | 19 |
| calls RtlEnter/LeaveCriticalSection (now callable; checks follow them) | 135 | 78 | 34 | 31 |

The stack-local class fails more often (23% against 5%), as its old rejection expected: Ghidra's C doesn't always
allow for a callee writing a local through its address. The check sorts them; `LIFT_STACK_CALLS=0` leaves the class out.

### Still rejected by the lifter (of 16,776)

call drops a stack argument (new, 29 Nov) 101 · call drops an argument the original passes 1,174 (now mostly r4/r5 or r10 to a virtual call; `reasons.tsv` names the
registers and the callee) · unknown name 609 (Ghidra's `_uStack`/`_iStack` pieces, shared vtable names) · hooks in its
calls 580 · addressed local not on the stack 366 · register input 269 · assignment to a register 190 · parse 143 ·
call through memory 98 · more than 64 branches 50 · other imports about 150.

In checks, the imports that most often end a lifted run unjudged: NtAllocateVirtualMemory (300 functions),
NtFreeVirtualMemory (140), a critical section held by another thread (122), KeTlsGetValue (51).

## Gates

1. Runtime checks: 16 runs, no crash.
2. Frozen-grid pixel gate: not available on this base (D3D12 `main`; the benchmark lives in the ReGPU-V work).
3. Kept build, checking off:
   - 28 Nov build (5,674): boots, menu 90 s, AI race 180 s, no freeze or crash.
   - **Frame rate, 28 Nov build: a real 3% slower than the plain build.** Four interleaved AI races each (`ab.sh`,
     frames 60-180 s, 720p 2x MSAA uncapped): kept 103.2, 104.8, 103.1, 104.3 (mean 103.9); plain 105.2, 107.7, 108.8,
     106.9 (mean 107.2); every plain run above every kept run. Likely cause: each lifted call went through `LiftRun`
     (out of line, a static's guard, three switches, a hash lookup when `FM2_LIFT_ENABLE` is set) and every load and
     store tested two thread-local switches. Since 29 Nov a build without the store log calls the lifted function
     straight from its wrapper (`LIFT_DIRECT`, `src/decomp/lift.h`) and its loads and stores are plain. **Not
     measured yet.**
   - 29 Nov build (6,365, `LIFT_DIRECT`): menus tour completed; four AI races of 180 s, no crash or freeze.
   - **Frame rate, 29 Nov build: no slowdown in the race; loading 13 s longer.** The old 60-180 s window measured
     the two builds at different points of the race, because the kept build stays on the loading screen longer
     (frame timelines and `perf` profiles of both builds, 29 Nov). `ab.sh` now measures 120 s from 30 s after the
     race starts (first second under 200 fps after the ~350 fps loading screen, polled every second). Four rounds:
     kept 117.5, 114.5, 114.4, 117.6 (mean 116.0); plain 114.4, 117.2, 116.3, 113.7 (mean 115.4). The absolute
     numbers read high, since a one-second poll step takes a bit over a second; only the comparison counts. The
     28 Nov "3% slower" was very likely the same artefact. **Race start: kept 26 s, plain 13 s, in every run**:
     one function, found by bisecting with `FM2_LIFT_ENABLE` (13 steps of one race start each):
     `82774DA0` passes a ninth argument on the stack (`stw r11,84(r1)` before its call), which Ghidra's C drops; the
     callee then read a stale flag. The check couldn't see it: during a check the slot still held the original's
     value. `lift.py` now rejects a call when the original stores to a stack-argument slot (r1+0x50 and up) it never
     loads or takes the address of ("call drops a stack argument": 101 functions, 59 of them kept before).
   - **29 Nov build without them (6,306):** race start 13-14 s like plain; four rounds, no crash: kept 114.8, 115.7,
     116.9, 116.3 (mean 115.9); plain 114.8, 111.9, 116.8, 116.7 (mean 115.1).
   - Lesson for the check: a value the original leaves in memory the lifted one doesn't write (a stack slot below the
     caller's frame) looks identical in a twin run. Worth a check-side test: poison the callee's outgoing argument
     area before the lifted run.
4. "No other score moved": of the 5,674 kept on 28 Nov, 5,896 of that day's liftable set are kept now; a per-function
   comparison of the two kept sets hasn't been made.

## Deck setup

Ghidra 12.2 + JDK 25 in the `regpu` distrobox (`tools/decomp/ghidra/ghidra.sh`, README "On Linux"). Build folders:
`build/deck-tu` (plain), `build/deck-tu-cov` (coverage), `build/deck-tu-lift` (store log + all lifted, for checks),
`build/deck-tu-kept` (kept only). Scripts: `tools/decomp/deck/` (README "On the Steam Deck"). The game runs through
the FM2-ReGPU worktree's `tools/deck/run.sh` (Proton, its own prefix, profile `TU`).

One full round on the Deck: coverage on 8 routes 20 min, LiftInfo 71 s, `lift.py` 2 min, check build 2-15 min,
16 check runs 40 min, `--keep` 2 min, kept build 1-7 min, `ab.sh 4` 30 min.
