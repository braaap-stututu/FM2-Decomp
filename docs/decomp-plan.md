# Plan: continuing the Forza Motorsport 2 decompilation

Written 2026-11-27. Audience: the user and the Claude Code agents that will execute this.
Tooling referred to here lives on the `fm2-decomp` branch (`tools/decomp/README.md` is the reference).

## Decisions (the user, 27 Nov 2026)

- **No XDK / devkit:** no Xbox 360 compiler is available, so **Track B (byte-matching) is dropped** before its spike;
  the plan is Track A only. (decomp.me's hosted `msvc_ppc_14.00.2110` stays a possible later check, not a dependency.)
- **Lifted code, knowledge base and diaries stay local** for now (not a private repo yet): `out/lift`,
  `out/decomp/knowledge`, `out/decomp/attempts` on each machine, outside git; the public-repo guard still applies.
- **TU4 goes onto the Deck** (the user copies `Documents\fm2\update\default.xexp` to
  `/home/deck/claude projects/FM2/update/`), so the Deck can build the TU configuration and run checks.

## 1. Assessment

**Where FM2 stands.** The decomp branch (20 commits, 1-2 Nov 2026, 100 commits behind `main`) is a *functional*
decomp: Ghidra C is turned into C++ that replaces recompiled functions, and each replacement is judged at runtime
against the original on the same registers and memory.

| | functions |
|---|---|
| total | 50,729 |
| named by rule (start-up constants, RTTI, libraries, Lua) | about 26,300 |
| unnamed game code | 24,391 (63% of code) |
| lifted automatically and kept after checks | 3,733 (2,107 strict) |
| hand-replaced and checked | 13 |
| recompiled functions still needed for boot + one race | 16,112 |

The valuable asset is the checker (twin runs, race detection, caller-read register comparison, branch coverage
before a function is kept). Nothing in the pipeline is yet driven by agents per function: `lift.py` is one
mechanical pass, and what it rejects or what fails a check is simply left.

**What the precedents imply.**

- **Byte-matching FM2's game code has no precedent.** FM2 is Xbox 360 MSVC with LTCG. Every Xbox 360 match found
  is a non-LTCG or debug build: Rock Band 3 (https://github.com/freeqaz/rb3-xenon, /O1, no LTCG, 98.9% of game
  code) and Dance Central 3 (debug build with a map; its FAQ calls most 360 games "not advised" because of LTO).
- **Halo 2** (https://github.com/kirklandsig/halo2-decompiled) shows LTCG can be matched on x86 by building the
  whole game as one LTCG image and comparing each function (10,992 of 11,326 game functions by their measure). It
  needs the whole program in source before any function scores, costs 10-40 s per variant, and nobody has done it
  for PowerPC. FM2 is about 4.5 times larger and has no symbols.
- **GT4** (https://github.com/gustavocanepa/gt4-decomp, 98.4% of functions in about 7 weeks) and RB3 show what
  agent pipelines do *when an automatic judge exists*: small units, a pass/fail verdict the model cannot argue
  with, deduplication, sister-game reuse, a shared knowledge base. The lesson that transfers is the loop, not the
  matching.
- FM2 already has a judge, of a different kind: behaviour on real calls, not bytes. That is weaker evidence than
  a byte match (it only covers inputs that occurred) and it is honest only if reported that way.

## 2. Recommended strategy

**Two tracks, with functional lifting as the backbone.**

- **Track A (backbone): functional lifting judged by the runtime checker**, driven by an agent loop, ordered by
  coverage. The goal is the one the branch already states: a build that runs boot + race, then the routes, without
  recompiled code for those functions.
- **Track B (opportunistic): byte-matching only where it is cheap**, meaning libraries that were prebuilt without
  LTCG and whose source is public (Lua, SQLite, possibly parts of the CRT/XDK). Its payoff is exact names, types
  and source for those 3,689 library functions, plus a pinned compiler version. It is not a route to matching
  the game.

**Decide Track B with a time-boxed spike (2 agent-days, hard stop).**

1. Find out whether the user has an XDK with the 2007-era compiler (decomp.me lists `msvc_ppc_14.00.2110`). If no
   compiler can be run locally in day 1, the spike fails.
2. Pick 10 small functions: 6 from Lua and SQLite (identify exact versions from strings first), 4 leaf game
   functions with no calls.
3. Compile, mask relocations, compare word by word.

- **Pass:** at least 4 of the 6 library functions match with one fixed flag set. Then Track B continues for
  public-source libraries only, capped at 10% of total effort.
- **Fail:** fewer than 4, or flags differ per function. Drop Track B; record why in the knowledge base.
- The 4 game functions are information only. Even if some match, do **not** start game-code matching: leaf
  functions are the ones LTCG changes least, so they say little about the rest.

**What not to do.**

- Do not attempt a Halo 2-style whole-program LTCG match of FM2. Revisit only if a sister build with symbols and a
  non-LTCG or debug configuration turns up (Phase 1 checks this).
- Do not port the project to jeff/decomp-toolkit splitting unless Track B passes; the functional track does not
  need object files.
- Do not let agents declare success. Only the checker's output counts (Macabeus' study: false "match" claims
  are a main failure mode without a tool verdict).
- Do not count a function as done on a single route, or with unexercised branches, except through the existing
  `LIFT_BAIL` rule.
- Do not commit lifted or decompiled code to the public repository.

## 3. Phases

Effort is rough and in agent-days of supervised work; unknowns are marked.

### Phase 0: rebase and re-baseline (2-3 days, Windows PC)

- Rebase `fm2-decomp` onto current `main` (expect conflicts in `tools/patch_mem.py`, `src/kernel/imports_rtl.cpp`,
  hooks and CMake). Decide with the user whether to target `main` or `regpu-v`: the frozen-grid benchmark lives on
  `regpu-v`, so the frame gate (below) is unavailable until that lands.
- Re-run indexing, Ghidra import/export, `lift.py`, and the checked routes.
- **Exit:** check build boots and races; the 13 hand replacements pass; the kept count is re-measured and
  recorded (it may differ from 3,733 because hooks changed); numbers go into `docs/decomp-status.md`.

### Phase 1: naming and sister games (5-8 days, mostly Deck, parallel with Phase 2)

- **Symbols hunt (do first, 1 day).** Unknown today: whether any FM3, FM4, PGR3, PGR4, FM2 demo or prototype
  build ships a PDB, .map, debug XEX, or unstripped strings (assert text, `__FILE__` paths). Task: scan every
  build the user owns for those, and write the result, including "nothing found", to
  `knowledge/sister-builds.md`. Do not download leaked material; list what the user would have to supply.
- Extend `libmatch.py` from PGR4 to FM3 and FM4: reloc-masked byte correlation plus string and call-graph
  anchors (RB3's method). Shared engine code gets one name across games; record confidence per match.
- Assert/log strings, SQL text (`sqlmap.py`) and Lua binding names propagated to callers and callees through
  `xrefs.json`.
- RTTI: replace `Class::vfN` with real method names where a sister game, a string or a Lua binding identifies the
  slot. Record folded functions as one entity with several aliases.
- Agent-proposed names for the rest, only with stated evidence (string, caller, table), written to `names.txt`
  with a confidence column. Low-confidence names keep a `maybe_` prefix.
- **Exit:** every function in the boot+race set has a name or an explicit "unknown"; unnamed game code below
  50% of code; the sister-build question is answered in writing.

### Phase 2: the agent loop (8-12 days to build and tune, then it runs)

Modelled on GT4's `autoloop.py` and Halo 2's coordinator-plus-lanes, with FM2's checker as judge.

**Unit of work:** one function that `lift.py` rejected or that failed a check. Functions `lift.py` handles
unaided never reach a model.

**Queue:** from `coverage.py`, bottom-up (callees first), boot+race set first, largest impact first (bytes times
call count), one representative per group of identical functions. Build `dedup.py` for exact and reloc-masked
duplicates; a kept lift is applied to the whole group and each member is still checked.

**Prompt contents (fresh session, no tools):**

- the PowerPC disassembly and Ghidra's C with applied parameters;
- live-in and caller-read live-out registers from `livein.py`;
- names of callers, callees, strings and the class from RTTI;
- the two most similar already-kept lifted functions;
- the knowledge files (below);
- the attempts diary for this function, and the checker's last verdict (which register or bytes differed, on
  which call, or the `report.tsv` rejection reason).

**Model ladder:** Haiku, then Sonnet, then Opus only for functions that produced a near miss (compiles, most
calls pass). Budget per function is fixed up front (suggest 3 attempts per rung, then park). Parked functions
are grouped by cause of first failure, as Halo 2 does, so one tooling fix can clear a group.

**Judge, in three stages:**

1. Compiles with clang-cl (seconds; runs on either machine).
2. Replay judge (new, to build): record register state and the bytes read for N real calls during a route, then
   run original and candidate against those fixtures offline. This gives seconds-level feedback. Feasibility is
   unproven; time-box to 3 days, and fall back to stage 3 only if it fails.
3. The existing checked routes, batched: many candidates per run, `--keep` rules unchanged, `bisect_w.py` for
   breakages.

**Lanes:** one coordinator session owns the queue, the diary and merges; 4-8 lane agents each own a disjoint
address range or subsystem. Lanes never edit the checker or the knowledge base directly; they propose changes.

**Files to create (private repo, see Phase 4):** `knowledge/msvc-ltcg-ppc.md` (register passthrough, folded
functions, save/restore helpers), `knowledge/ghidra-pitfalls.md` (dropped arguments, folded constants, 32/64-bit
compares, `undefinedN` floats), `knowledge/lift-idioms.md` (how to write against `lift.h`),
`knowledge/classes/` (layouts from RTTI and use), `knowledge/sister-builds.md`, `attempts/<address>.md` (diary),
`COORDINATION.md` (lane ownership, checkpoints).

**Exit:** on a 200-function pilot from the boot+race set the loop runs unattended for 24 hours, no function is
attempted twice with the same input, and cost per kept function is measured in tokens and wall time.

### Phase 3: coverage-driven lifting (open-ended; first milestone 3-5 weeks, uncertain)

- Milestone 1: boot + race set. Target the 16,112 functions; report the remainder by cause.
- Milestone 2: the menu and career routes already in `tools/decomp/fx/`.
- Milestone 3: new routes for uncovered code (multiplayer, auction house, replays, photo mode).
- Functions that calls into kernel imports or hooks make uncheckable stay recompiled and are listed, not hidden.

### Phase 4: regression gates and machine split (set up during Phase 0-2)

**Gates, all required before a batch is merged into the kept set:**

1. Runtime checks: zero judged differences on at least two routes, on two runs (race detection makes single
   runs unreliable).
2. Frozen-grid benchmark with lifted functions enabled and checking off: frames byte-identical to the
   recompiled build (needs `regpu-v`).
3. Route scripts complete with no freeze (`runwatch.py`), and frame rate no worse than the baseline within noise.
4. "No other score moved": a batch may not turn any previously kept function into a failure.

**Machines.**

| Windows PC (TU4, Ghidra) | Steam Deck (base disc) |
|---|---|
| Ghidra import/export, `LiftInfoFm2` | rebase work, tooling, `dedup.py`, loop orchestration |
| checked routes, frozen-grid gate | compile-only judge stage (clang-cl + xwin) |
| replay-fixture recording | sister-game indexing (FM3/FM4/PGR4), naming, knowledge base |
| final keep decisions | prompts and model calls |

All decomp addresses are TU4, so the Deck cannot run checks today. Task for the user: decide whether to copy TU4
to the Deck. Until then the Deck never marks anything as checked. If the old FX-8350 test PC is still available,
keep it as a second checker.

Lifted code, Ghidra exports, fixtures, the knowledge base and diaries live in a **private** repository (or a
synced folder) shared between the two machines. The public repo gets tools and counts only.

## 4. Metrics and risks

**Report four numbers, never one percentage:**

1. **Named**: split by source (rule, sister game, agent with evidence, `maybe_`).
2. **Lifted and checked**: kept by the checker; state strict vs imports-followed, and how many rely on
   `LIFT_BAIL`.
3. **Replaced in the running build**: enabled by default in a build that passes all gates.
4. **Matched**: byte-identical (Track B only; expected to be zero or library-only).

Give each as functions and as code bytes, against both the 50,729 total and the boot+race set, with duplicate
groups counted once and noted. Also track: parked functions by cause, checker false-alarm rate (raced or
unchecked calls), tokens and hours per kept function, and frame-rate change. "Checked" always means "agreed with
the original on the calls that happened", and status reports should say so.

**Risks.**

| Risk | Mitigation |
|---|---|
| LTCG register passthrough (callers relying on r4, r5, f2 after a call) | keep liveness-based compares; prompt always carries live-in/live-out; knowledge file; never widen the lifter's assumptions without a failing example |
| Ghidra drops arguments, folds constants, sign-extends pointers | `apply_params` stays mandatory; lifter rejections stay; the agent sees disassembly, not only C |
| Threads racing checks | twin runs and "raced" verdicts stay; two runs per gate; replay judge removes the race for stage 2 |
| Coverage gaps (branches never run) | keep the every-branch rule; add routes rather than relaxing it |
| Game code leaking into the public repo | private repo for all lifted output; a pre-commit check on the public repo that rejects files under `out/`, `knowledge/classes/` and anything containing lifted markers |
| Cost runaway | per-function budgets, model ladder, dedup, park-and-group |
| Community concerns about AI decomp (decomp.dev is being sunset, citing AI-finished forks of others' projects; DC3 forbids AI) | this is the project's own repo: state AI involvement openly; do not submit AI output to projects that forbid it; do not fork and "finish" others' work; credit tools and precedents; do not depend on decomp.dev |
| Track B absorbing time | the spike's hard stop and the 10% cap |

## 5. First-week checklist

1. Create a private repo for lifted output, knowledge and diaries; add the pre-commit guard to the public repo.
2. Rebase `fm2-decomp` on `main` (ask the user: `main` or `regpu-v`); build the check configuration.
3. Re-run indexing, Ghidra import/export and the checked routes; write `docs/decomp-status.md` with re-measured
   numbers.
4. Symbols hunt across all owned FM2/FM3/FM4/PGR3/PGR4 builds; write `knowledge/sister-builds.md`.
5. Ask the user about XDK compiler access; if available, run the Track B spike and record pass/fail.
6. Write `dedup.py` and report how many functions are exact or reloc-masked duplicates.
7. Seed the three knowledge files from the hazards already described in `tools/decomp/README.md`.
8. Export `lift.py` rejections and check failures for the boot+race set, grouped by cause: this is the first
   agent queue.
9. Prototype the replay judge on 20 functions; decide go/no-go by day 3 of that work.
10. Run the loop by hand on 20 functions (one model, no ladder) to tune the prompt before automating.
