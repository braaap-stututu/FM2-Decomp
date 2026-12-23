# The AI's paths: how they are made, and how to make your own

Read from Forza Motorsport 2's files and code, and checked against where AI cars really drive.

## The short version

- **A path is one number for every 2 m of track:** how far left or right to drive. +1 is the road's left edge, 0 the middle, -1 the right edge.
- **All AI cars start from one line per track,** the "optimal" one. The other lines are small offsets from it.
- **A path has no speeds.** Each AI works those out for its own car as it goes ([ai-guide.md](ai-guide.md)). So you only draw where, not how fast.
- **You can add your own without touching the game's files,** with a mod folder and `tools/decomp/aipaths.py`.

## The files

In `Media/AI/Tracks`, one set for each layout (`tsukuba_00`; `_r` is the same track the other way round):

| File | What it holds |
|---|---|
| `.geo` | The track: a point in the middle of the road every 2 m, a vector to the road's left edge there, the walls, the kerbs, and **`fChiOptimal`, the line the AI drives** |
| `.seg` | The corners and straights: where each begins, its apex and its end, how sharp it is, and its kind |
| `Level1`-`Level3/*.bin` | Two more lines each, as offsets from the optimal one |
| `.irt` | Five wider offsets, up to a whole lane |
| `SegmentProfiles/<track>/Default.bin` | Notes by hand for each corner, such as a factor on the speed going in and coming out |
| `.pit` | The ways into and out of the pits |

They describe themselves: a list of names, kinds and places in plain text, then the numbers. `tools/decomp/mlp.py <file>` prints one.

**Where a path runs** at point i: `centre[i] + normal[i] * chi[i]`. In the files Z is up; X and Y are the ground.

## The lines

- **`fChiOptimal` is what they really follow.** In a race in New York, drivers on line 1 were 2% of half the road's width from it on average.
- **`Level1` to `Level3` go with a driver's line number.** Weaker drivers use 2 and 3 more often. By the AI's own sum, `Level1` is as fast as the
  optimal line and `Level3` 1 to 2 seconds a lap slower. A driver can take a new one at each corner.
- **The offsets are stored as a few pins for each corner:** at which point, how far across, and at what slope. A smooth curve runs through them.
- **They never leave the road:** in all 55 lines I added up, no point was past a wall.

How the makers found the optimal line isn't in the game. It uses the whole road and is about 1% quicker than the straightest line I can work out, so it was
probably searched for by lap time.

## Making a new one

```
python3 tools/decomp/aipaths.py list
python3 tools/decomp/aipaths.py show tsukuba_00
python3 tools/decomp/aipaths.py make tsukuba_00 MyLines
```

Then put the folder `MyLines` in `Documents/fm2/mods`. To go back, take it out.

- `show` gives each line's length and a lap time by the AI's own way of planning. Use it to compare lines; it isn't a real lap time.
- `make` draws the straightest line the road allows.
- For a line of your own, `export` the track, change `chi` or draw over the edges in any program, and bring it in with `adopt`.

**What to look out for:**

- Keep it smooth. The AI takes the bend at a point from the line 14 m either side, so a small kink looks like a sharp corner and it brakes for it.
- Stay 1 m inside the road's edge, half a car. The game's own lines go right up to it where there is a flat kerb.
- **Leave more room to walls: 2.25 m from the middle of the car.** With 1 m, all cars in a New York race hit the same wall. `make` and `adopt` see to this.
- The offsets of `Level1` to `3` and `.irt` are added to your line. With a very different line they can run off the road there.
- The corner notes were made for the old line. If the AI brakes oddly in one corner, look there.

**Tried in the game** (New York, 8 AI cars, one race each):

| Line | How far the cars stayed from it, of half the road's width | Mean speed |
|---|---|---|
| The game's own | 2.5% | 38.0 m/s |
| From `make` | 4% | 37.3 m/s |
| The game's own, turned, mirrored and resized, then brought back by `adopt` | 2% | 37.4 m/s |
| The left edge of the road, all the way round | 4% | 28.7 m/s, and into the walls at the corners |

One race each can't tell 37 from 38 m/s: races of the same kind differ that much.

**Not checked:** whether the driving line you see on the road moves along with it. The game does plan speeds along this same line on the player's side, so it may.

## Taking over a path from another game

```
python3 tools/decomp/aipaths.py adopt suzuka_00 other_line.csv MyLines
```

You need the line as points in order: `x,y,z` on each row, or just `x,z` (the ground), for one whole lap.

- **Don't copy coordinates.** Every game has its own origin, scale, and side that is left. `adopt` finds the turn, scale, mirror image and direction by the shape of the
  track, lays the line over this one, and turns it into chi.
- **It says how well that went:** `off` is how far the line stays from the middle of the road on average, in m. 2 to 4 is normal for a racing line. Above 6 it writes nothing, as
  it isn't the same track.
- `held` is how many points it had to pull back onto the road. A lot of them means the two versions of the track differ there.
- **How exact is it?** The game's own line, turned, mirrored, resized by 7% and reversed, came back to within 6 cm on average. A line that really differs came back to
  0.2 to 1.1 m, as it can only be laid by its shape.
- **For an exact fit, give the other game's middle of the road too:** `adopt suzuka_00 other_line.csv MyLines other_middle.csv`, both going the same way.
- **The other game's speeds are no use here.** The AI ignores them and plans its own. Braking points and gears don't carry over either.
- The other way round works too: `export` gives you this game's line and road edges as plain points.
