#!/bin/bash
# The end of a round (round2.sh) without its checks: keep from the ledger as it stands with the current lift.py, the
# kept build and the gates. For a lifter or runtime fix after a round's kept build failed (7 Dec: round 72's logged
# copies deadlocked; the checks needn't run again).   TAG=NN INFO=out/lift-info16 keepgates.sh
S=${ROUND_STATE:-$HOME/fm2-round-state}
D="/home/deck/claude projects/FM2-decomp"; cd "$D"
P(){ echo "$(date +%H:%M) keepgates: $*" >> $S/progress.md; }
P "start (tag $TAG)"
distrobox enter regpu -- env LIFT_RACY_OK=${LIFT_RACY_OK:-} LIFT_LOGGED_INDIRECT=${LIFT_LOGGED_INDIRECT:-1} python3 -I tools/decomp/lift.py $INFO/info.jsonl --keep ${KEEP_LEDGER:-out/ledger.tsv} > $S/round_keep.log 2>&1
P "keep: $(tail -1 $S/round_keep.log | cut -c1-120)"
rm -rf out/lift-kept$TAG; cp -a out/lift out/lift-kept$TAG
distrobox enter regpu -- cmake --build build/deck-tu-kept --target fm2 >> $S/round_build.log 2>&1 || { P "FAILED kept build"; exit 1; }
P "racestart: $(tools/decomp/deck/racestart.sh build/deck-tu-kept/fm2.exe)"
grep -oh 'lifted_[0-9A-F]*' out/lift/lift_*.cpp | sed 's/lifted_//' | sort -u > $S/kept$TAG.txt
TS(){ BISECT_BASE=$S/kept$TAG.txt timeout 400 python3 -I tools/decomp/deck/bisect.py build/deck-tu-kept/fm2.exe $S/kept$TAG.txt tourshot "$S/cpaint_stop.txt:TU-career:450,240,610,360:70" 2>&1 | head -1; pkill -f "deck/bisect.py build"; sleep 2; }
T1=$(TS); case "$T1" in *BAD*) T1="$T1; retry: $(TS)";; esac
P "tourshot: $T1"
for g in "racefreeze 40:3600" "raceshot 32:480,640,800,710:50"; do P "$g: $(BISECT_BASE=$S/kept$TAG.txt python3 -I tools/decomp/deck/bisect.py build/deck-tu-kept/fm2.exe $S/empty.txt ${g} 2>&1 | head -1)"; done
P "racefps: $(BISECT_BASE=$S/kept$TAG.txt python3 -I tools/decomp/deck/bisect.py build/deck-tu-kept/fm2.exe $S/empty.txt racefps 30:120:9800 2>&1 | head -1)"
tools/decomp/deck/ab.sh 4 build/deck-tu-kept/fm2.exe build/deck-tu/fm2.exe > $S/ab$TAG.log 2>&1
P "ab: $(awk '{print $1,$2}' $S/ab$TAG.log | paste -sd' ')"
P "DONE"
