# Research behind docs/decomp-plan.md (27 Nov 2026): FM2's decomp state and precedents (sources: the URLs named; web research that day)

## The user and setup
- Works on Xbox 360 static-recompilation ports (FM2, FM3, FM4, PGR3, PGR4) with Claude Code agents doing most of the work.
- Machines: a Windows PC (Ryzen 7 9800X3D, RX 7900 XTX; Ghidra at D:\ghidra, the FM2 title update TU4 is there) and a
  Steam Deck (SteamOS; builds Windows exes with clang-cl + xwin in an Arch distrobox, runs them through Proton; has only
  the FM2 base disc, not the title update, as of 27 Nov 2026).
- Wants a concrete plan to continue the FM2 decomp, informed by other projects (GT4 especially, and AI-assisted ones).

## FM2 port (zer0ducksgiven/Forza-Motorsport-2-ReGPU)
- Static recompilation with ReXenon (their XenonRecomp fork): ~50,729 functions of PowerPC (Xenon) code turned into C++
  that runs on PC. Retail build compiled with MSVC for Xbox 360 **with link-time code generation (LTCG)** (the decomp
  branch notes: "with link-time code generation a caller can rely on a callee leaving r4 or f2 set"; identical small
  functions folded by the linker). No debug symbols / PDB. Release builds run the title-updated exe (TU4).
- Game data is SQLite (gamedb.slt, 169 tables), careers in SQLite too; profile saves AES+HMAC keyed by XUID (decoded).
- Hooks in src/hooks address game functions directly; a disc<->TU address remapper exists (tools/xexremap.py).
- On 27 Nov 2026 the renderer was swapped for ReGPU-V (Vulkan) on a branch `regpu-v` (separate work; mention only if
  relevant: e.g. the frozen-grid AI benchmark with byte-identical frames is a ready regression test for lifted code).

## The FM2-decomp branch (origin/FM2-decomp, 20 commits on 1-2 Nov 2026, AI-co-authored, ~100 commits behind main now)
Goal stated: "XenonRecomp still runs the game. This folder is for understanding it, and for replacing pieces of it with
real C++ one function at a time, each checked against the original." And: "The road to a build without the recompiled
code". It is a **functional (non-matching) lifting** approach, not byte-matching.

Pipeline:
1. Indexing (Python): rtti.py (C++ classes/vtables), xrefs.py, libmatch.py (code shared with PGR4 = Xbox SDK),
   luabind.py (Lua bindings), symbols.py (names from RTTI vf slots, Lua bindings, start-up constants, libraries, a hand
   list names.txt).
2. Ghidra 12.2 with a custom `PowerPC:BE:64:Xenon` language (VMX128 SLEIGH generated from XenonRecomp's disassembler
   table; 13,988/13,988 VMX128 instructions decode as XenonRecomp does); scripts to import names, export C for every
   function, apply real parameters.
3. Replace and check: decompiled functions go in as strong PPC_FUNC overrides; FM2_DECOMP_CHECK=1 runs the original too
   on the same registers/memory and compares.
4. Lifter (tools/decomp/lift.py, src/decomp/lift.h/.cpp): Ghidra C -> C++ automatically for functions whose call trees a
   check can see; checked at runtime against the original via a store log / overlay ("twin" runs: the original against
   an overlay of its own, race detection when another thread changed memory read, caller-read register comparison from
   a liveness pass (livein.py), nested checks, setjmp/longjmp, critical sections). A function is kept only once every
   branch has run in a passing check; untested early branches hand back to the original (LIFT_BAIL, 441 functions).
   Kept: 3,733 with calls through imports/pointers followed (2,107 with --strict). Tests run on a second PC (an FX-8350)
   via scheduled tasks and route scripts; coverage build (FM2_COVERAGE) sizes what runs.

Numbers (2026-11-01/02):
| total functions | 50,729 |
| start-up constants + Lua registrations | 17,543 |
| C++ virtual functions (1,154 classes) | 3,645 |
| libraries (Xbox SDK, FMOD, SQLite, XTS, Bink, Lua, fonts) | 3,689 |
| Lua bindings + the functions they run | 868 + 551 |
| hand-named | 54 |
| still unnamed game code | 24,391 (63% of the code) |
| Ghidra decompiles cleanly | 51,067 of 51,099 (99.94%) |
| hand-replaced & checked | 13 (C runtime: matched ~50M calls, ~5% faster; name hash; a D3D mat-vec product) |
| boot to a race runs | 32,193 functions; 16,077 were HashedName start-up constants, now generated natively (0 differ) -> 16,112 recompiled functions still run for boot + race |
Decompiled/lifted code is the game's code: kept out of the public repo (out/lift, D:\ghidra\export).

Known hazards they hit: LTCG non-standard register passing (callers relying on callee-preserved r4/f2/r5 passthrough),
Ghidra dropping call arguments and folding constants, 64-bit vs 32-bit pointer compares, identical-code folding,
threads racing the check, Lua longjmp.

## Research findings (web, 27 Nov 2026; URLs in the report)
- GT4 decomp (github.com/gustavocanepa/gt4-decomp, PS2 ee-gcc 2.96, matching): 30,370/30,874 functions (98.4%), 92.8% of
  code bytes, ~7 weeks from repo creation (2026-10-06); "AI agents (Anthropic's Claude) doing the bulk of the matching".
  Pipeline (TOOLS.md): autoloop.py picks one function per duplicate group (largest impact first), parallel jobs; prompt
  = asm + m2c draft + strings + 2 most similar solved functions + knowledge files + an attempts diary; Claude Code CLI,
  no tools, fresh session; model ladder Haiku -> Sonnet low -> Sonnet medium while "close"; budget per function;
  judge = compile with original compiler, relocations resolved, word-by-word compare; near misses -> decomp-permuter
  and CPU-only fixers; dedup.py (~14% of functions are exact duplicates); crossgame.py / neartwin.py port matches from
  sister games (GT3, Tourist Trophy); knowledge/ dir with codegen rules (gcc296-codegen-map.md), RTTI classes,
  coordination docs, checkpoints; one file per function under src/<subsystem>/<unit>/. Names from RTTI/script engine;
  no leaked symbols.
- Halo 2 (github.com/kirklandsig/halo2-decompiled, original Xbox, MSVC 7.1 /GL + /LTCG, matching, created 2026-10-01):
  10,992/11,326 game functions matched (82.75% by their measure) + Havok 1,435/1,436. First known LTCG match: whole game
  built as one LTCG image, each function compared against retail; custom calling conventions/deleted args/inlining
  reproduce. Coordinator Claude Code session + 4-8 "lane" subagents; scoring backend calibrated first; LTCG variant
  costs 10-40 s each vs ~2 s non-LTCG; gate = full image compared with baseline ("no other score moved"); open functions
  grouped by cause of first divergence. Havok (prebuilt, non-LTCG) matches per file.
- Rock Band 3 retail X360 (github.com/freeqaz/rb3-xenon): MSVC 16.00.10224.00 (XDK 2.0.11164), /O1, **no LTCG**; game
  code 98.9% matched; names transferred from sister builds (DC3 leaked PDB/map, Wii DWARF) via string matching,
  reloc-masked byte correlation, Ghidra, BinDiff; "AI-assisted (primarily Claude Code)" with an MCP orchestrator, Ghidra
  MCP, parallel worktrees. Tool: jeff (X360 fork of decomp-toolkit: XEX split, relocations, jump tables; .map input; no
  LZX XEX).
- Dance Central 3 (X360): 54.8% code; FAQ: most 360 games "not advised" (LTO); DC3 was a debug build with a map. Forbids
  AI. decomp.me has xbox360 compilers msvc_ppc_14.00.2110 and 16.00.11886.00.
- Other X360: Crackdown 2 (byte-matching, AI-written, AGENTS.md + MCP server), Kinect Sports (1.5% matched / 41.9%
  fuzzy), Viva Pinata (on hold for jeff improvements). No X360 LTCG matching precedent found anywhere.
- JSRF (original Xbox, MSVC 7.0 under Wine, 2026-11-19, Claude agents behind deterministic merge gates): states LTCG
  functions need a whole-program backend; one exists only in the Halo 2 work.
- Functional alternatives: Halo CE (re-implementation patched into the xbe, tested in xemu), FUEL (LTCG: "islands" with
  trampolines, non-matching functions relinked and tested dynamically), fuzzy-score tiers, static recomp + hooks.
- AI decomp results: Chris Lewis, Snowboard Kids 2 (N64) 100% matched May 2026 (Claude/Codex/GLM; unattended vacuum.sh
  loop with a difficulty scorer; Opus matched what Sonnet gave up on; hardest last ~10 needed the strongest model);
  Macabeus' study: Sonnet 4.6 74% match rate on 60 functions, most matches in the first attempts, failure modes:
  duplicate resubmissions, false "match" claims without a diff tool. No published $/function anywhere.
- decomp.dev is being sunset (citing AI-finished forks of others' projects).
- Common success factors: an automatic pass/fail judge, deduplication + cross-game reuse (sister builds with symbols),
  pin compiler version/flags early on ~10 small functions, a shared knowledge base of compiler idioms, small units of work.

## FM2-specific opportunities to weigh
- Sister games on the same engine/toolchain family the user already ports: FM3 (2009), FM4 (2011), PGR4 (2007, already
  shares the Xbox SDK code with FM2 via libmatch). Any with symbols/maps/debug builds? (Unknown: plan should include
  looking.) Forza Motorsport 2 demo / prototypes? (Unknown.)
- The XDK compiler for FM2's era (2007, MSVC ~14.00 for Xbox 360) may be obtainable from an XDK the user owns; decomp.me
  hosts msvc_ppc_14.00.2110. LTCG makes byte-matching unproven on X360 (Halo 2 shows a path on x86).
- The existing runtime-checked lifting gives a functional decomp path that doesn't need matching at all, plus the
  ReGPU-V frozen-grid benchmark for byte-identical frame regression tests.

## Sources (as found on 27 Nov 2026)
- GT4: https://github.com/gustavocanepa/gt4-decomp (README, TOOLS.md, PILOT.md, knowledge/), https://decomp.dev/gustavocanepa/gt4-decomp.json;
  GT3: https://github.com/gustavocanepa/gt3-decomp; PDTools: https://github.com/Nenkai/PDTools
- Halo 2: https://github.com/kirklandsig/halo2-decompiled (docs/MATCHING_WITH_LANES.md); Halo CE: https://github.com/halo-re/halo
- JSRF: https://github.com/andrewnakas/jsrf-decomp, https://github.com/andrewnakas/decompathon-xbox
- Rock Band 3 retail: https://github.com/freeqaz/rb3-xenon; jeff: https://github.com/rjkiv/jeff; Dance Central 3: https://github.com/rjkiv/dc3-decomp (docs/FAQ.md)
- Crackdown 2: https://github.com/matty45/Crackdown2-Decomp; Kinect Sports: https://github.com/SebaaMG/Kinect-Sports-Decomp;
  Viva Pinata: https://github.com/mparisi20/paradise; NFS MW: https://github.com/dbalatoni13/nfsmw
- decomp.me X360 compilers: https://github.com/decompme/decomp.me (cromper/compilers); FUEL LTCG notes: https://github.com/widberg/fmtk/wiki/Decompilation
- Completed decomps: zeldaret oot/mm/tp/tww, pmret/papermario, n64decomp/sm64 and banjo-kazooie, PrimeDecomp/prime, doldecomp/sms
- AI-assisted: https://blog.chrislewis.au/using-coding-agents-to-decompile-nintendo-64-games/,
  https://blog.chrislewis.au/the-unexpected-effectiveness-of-one-shot-decompilation-with-claude/,
  https://blog.chrislewis.au/snowboard-kids-2-is-100-decompiled/, https://gambiconf.substack.com/p/can-llms-really-do-matching-decompilation,
  https://github.com/albertan017/LLM4Decompile, https://github.com/RetroReversing/decompdecomp
- Static recompilation: https://github.com/hedge-dev/XenonRecomp, https://github.com/hedge-dev/UnleashedRecomp, https://github.com/rexglue/rexglue-sdk
