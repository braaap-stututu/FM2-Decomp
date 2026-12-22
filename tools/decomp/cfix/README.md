# Corrected C

`<ADDRESS>.c` replaces Ghidra's C for that function before lifting (`lift.py`, `cfix()`). For functions where Ghidra's C
is wrong in a way no lifter rule can see: a stack store moved past a read through a pointer, integers typed as floats
(so a conversion and a bit copy print alike), maths dropped between two calls. Written from the asm; the check judges it
like any other lifted function, so nothing here is trusted.

- The same dialect as Ghidra's output (`DAT_`/`FUN_` names, `undefined4`, casts). Parameters keep Ghidra's names, since
  their registers come from LiftInfo. A stack variable is `local_<hex>`: at entry r1 minus that.
- Float rules (`lift.py`, "fused"): in a function with multiply-adds, `a * b + c` and `a * b - c` round once (fmadds,
  fmsubs), `c + a * b` and `c - a * b` round the product first (fmuls, then fadds or fsubs).
- `fsel` is `if (x < 0.0)`, as Ghidra prints it.
- `82239C08` (22 Dec): counts to 0, 1 or 2; Ghidra typed it `bool`, so the lifted one could never return 2. No race
  reaches 2; the altered-state checks found it.
