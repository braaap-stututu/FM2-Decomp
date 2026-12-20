#!/usr/bin/env bash
# Linux / Steam Deck counterpart of the .cmd scripts in this folder (same Ghidra project, same scripts):
#   ghidra.sh import                      FM2's TU4 image into $PROJECTS/FM2, named, analysed   (import.cmd)
#   ghidra.sh export [out folder]         C for every function + report.tsv, default $EXPORT    (export.cmd)
#   ghidra.sh decompile <out.c> <addr>... just some functions                                  (decompile.cmd)
#   ghidra.sh apply_params [livein.txt]   real parameters from livein.py                       (apply_params.cmd)
#   ghidra.sh call_overrides [callsites.txt]  indirect calls' real arguments (callsites.py)
#   ghidra.sh stack_params [stackparams.txt]  callees' stack arguments (stackparams.py)
#   ghidra.sh vec_params [vecparams.txt]      functions' vector arguments (vlivein.json)
#   ghidra.sh vec_rets [vecrets.txt]          functions' vector results (vliveout.json & vwrites.json)
#   ghidra.sh run <Script.java> [args...] any script here, read-only                           (run_script.cmd)
#   ghidra.sh gui                         Ghidra's window                                      (ghidra.cmd)
# Defaults: GHIDRA=~/.local/opt/ghidra_12.2_PUBLIC, PROJECTS=~/fm2-ghidra/projects (Ghidra refuses paths with a .folder),
# EXPORT=~/fm2-ghidra/export (decompiled game code: keep it out of the repository), JAVA_HOME = a JDK 25.
# Once per install: python3 -I tools/decomp/ghidra/install_xenon.py  (the Xenon language, VMX128).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/../../../out"
CONFIG="$HERE/../../../config"
: "${GHIDRA:=$HOME/.local/opt/ghidra_12.2_PUBLIC}"
: "${PROJECTS:=$HOME/fm2-ghidra/projects}"
: "${EXPORT:=$HOME/fm2-ghidra/export}"
# 50,000 functions don't fit in the default 2 GB; the Deck has 16 GB in all
: "${GHIDRA_HEADLESS_MAXMEM:=9G}"
: "${MAX_CPU:=$(nproc)}"
export GHIDRA_HEADLESS_MAXMEM
if [ -z "${JAVA_HOME:-}" ]; then
  for j in /usr/lib/jvm/java-25-openjdk /usr/lib/jvm/default; do [ -x "$j/bin/java" ] && export JAVA_HOME="$j" && break; done
fi
[ -n "${JAVA_HOME:-}" ] && export PATH="$JAVA_HOME/bin:$PATH"
H="$GHIDRA/support/analyzeHeadless"
cmd="${1:-}"; shift || true
case "$cmd" in
  import)
    mkdir -p "$PROJECTS"
    # a copy of the symbols: symbols.py rewriting them during an import left Ghidra with half the functions
    cp -f "$OUT/decomp/symbols.txt" "$PROJECTS/symbols.txt"
    exec "$H" "$PROJECTS" FM2 -import "$OUT/tu4/image.bin" -overwrite \
      -loader BinaryLoader -loader-baseAddr 0x82000000 -processor PowerPC:BE:64:Xenon \
      -scriptPath "$HERE" -preScript ImportFm2Symbols.java "$PROJECTS/symbols.txt" "$CONFIG/fm2_tu4.toml" "$CONFIG/fm2_switch_tables_tu4.toml" \
      -max-cpu "$MAX_CPU" -log "$PROJECTS/fm2-import.log" -scriptlog "$PROJECTS/fm2-script.log" < /dev/null ;;
  export)
    dest="${1:-$EXPORT}"; mkdir -p "$dest"
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis -readOnly \
      -scriptPath "$HERE" -postScript ExportAllFm2.java "$dest" -max-cpu "$MAX_CPU" < /dev/null ;;
  decompile)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis -readOnly \
      -scriptPath "$HERE" -postScript DecompileFm2.java "$@" < /dev/null ;;
  apply_params)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis \
      -scriptPath "$HERE" -postScript ApplyParamsFm2.java "${1:-$OUT/decomp/livein.txt}" < /dev/null ;;
  vec_params)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis \
      -scriptPath "$HERE" -postScript ApplyVecParamsFm2.java "${1:-$OUT/decomp/vecparams.txt}" < /dev/null ;;
  vec_rets)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis \
      -scriptPath "$HERE" -postScript ApplyVecRetFm2.java "${1:-$OUT/decomp/vecrets.txt}" < /dev/null ;;
  stack_params)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis \
      -scriptPath "$HERE" -postScript ApplyStackParamsFm2.java "${1:-$OUT/decomp/stackparams.txt}" < /dev/null ;;
  call_overrides)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis \
      -scriptPath "$HERE" -postScript ApplyCallOverridesFm2.java "${1:-$OUT/decomp/callsites.txt}" < /dev/null ;;
  run)
    exec "$H" "$PROJECTS" FM2 -process image.bin -noanalysis -readOnly \
      -scriptPath "$HERE" -postScript "$@" < /dev/null ;;
  gui)
    exec "$GHIDRA/ghidraRun" ;;
  *) sed -n '2,12p' "$0"; exit 1 ;;
esac
