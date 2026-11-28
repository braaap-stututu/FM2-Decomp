# FM2 decomp: status

Re-measured 2026-11-28 on the Steam Deck after the rebase onto current `main` (Phase 0 of the plan). All addresses
TU4. "Checked" means "agreed with the original on the calls that happened", nothing more.

## Numbers

| | functions | notes |
|---|---|---|
| in the executable | 50,730 | `xrefs.py` |
| named (any source) | 21,528 given to Ghidra | `symbols.py`; libmatch (PGR4) not run on the Deck |
| ran in boot + menu + AI race | 15,743 (3,191 KB) | `coverage.py`, two routes: menu 70 s, AI race 150 s |
| lifted by `lift.py` | 9,976 | the rest: reasons in `out/lift/report.tsv` (top: stack locals and calls 1,655; call drops an argument 1,453) |
| judged in checks | 7,916 | 2 routes x 2 runs, `FM2_DECOMP_CHECK=lift`, 3.1 M calls |
| differed at least once | 372 | |
| **kept** (never differed, every branch run) | **5,674** | 1,435 more passed with branches that never ran |
| hand replacements (`src/decomp`) | 13 | pass (60 M calls, 27 Nov) |
| matched (byte-identical) | 0 | Track B dropped: no XDK compiler |

The previous count (3,733 kept, PC, before the rebase) used other routes and the older XenonRecomp output, so the
two aren't directly comparable.

## Gates

1. Runtime checks: four runs, zero crashes after the ReXenon fixes (commit "Lifted checks on ReXenon output").
2. Frozen-grid pixel gate: not available on this base (D3D12 `main`; the benchmark lives in the ReGPU-V work).
3. Kept build (`-DFM2_LIFTED=ON`, checking off): boots, menu 90 s, AI race 180 s, no freeze or crash.
   Race 99.7 fps against 107.8 for the recompiled-only build (one run each, frames 30-180 s, 720p 2x MSAA
   uncapped; run-to-run noise on this route is large: needs interleaved A/B runs before it means anything).
4. "No other score moved": first measurement, nothing to compare yet.

## Deck setup

Ghidra 12.2 + JDK 25 in the `regpu` distrobox (`tools/decomp/ghidra/ghidra.sh`, README "On Linux"). Build folders:
`build/deck-tu` (plain), `build/deck-tu-cov` (coverage), `build/deck-tu-lift` (store log + all lifted, for checks),
`build/deck-tu-kept` (kept only). Lifted code and check tables stay in `out/` (never committed).

## Next

- Interleaved A/B frame-rate runs of kept vs plain; if the drop is real, find which lifted functions cost it.
- More routes (career, garage, other tracks) so the 1,435 with unrun branches can be judged.
- The first agent queue: the 372 that differed and the top lifter rejections, grouped by cause (plan, Phase 2).
- Symbols hunt and libmatch against FM3/FM4/PGR3 builds on the Deck (plan, Phase 1).
