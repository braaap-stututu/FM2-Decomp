#!/bin/bash
# A check round, 4 Dec: the ledger (tools/decomp/ledger.py) holds every check of unchanged code, so check runs enable
# only the functions it hasn't verified (FM2_LIFT_ENABLE, unverified.py); the second pass is for the race routes only
# (menu routes are deterministic); the keep reads the ledger. Then the kept build and the gates as before.
# Env: ALL (lift set), TAG, INFO. $S/ledger_rounds.txt lists "set:glob" for the earlier rounds.
S=${ROUND_STATE:-$HOME/fm2-round-state}; mkdir -p "$S"  # progress.md, logs, kept lists, ledger_rounds.txt
D="/home/deck/claude projects/FM2-decomp"; cd "$D"
P(){ echo "$(date +%H:%M) round: $*" >> $S/progress.md; }
P "start (set $ALL, ledger mode)"
# the lifter the set was made with, for the keep at the end: lift.py changing during a round kept bodies no check had
# run (round 61, 5 Dec: race start None)
rm -rf $S/lifter && mkdir -p $S/lifter && cp -r tools/decomp/lift.py tools/decomp/ppcdir.py tools/decomp/cfix $S/lifter/
rm -rf out/lift && cp -a $ALL out/lift && touch out/lift/*.cpp
distrobox enter regpu -- cmake --build build/deck-tu-lift --target fm2 > $S/round_build.log 2>&1 || { P "FAILED check build"; exit 1; }
P "check build done"
mkdir -p out/check-before$TAG && mv out/check_*_[ab].tsv out/differs_*_[ab].txt out/check-before$TAG/ 2>/dev/null
python3 -I tools/decomp/ledger.py $ALL out/ledger.tsv $(cat $S/ledger_rounds.txt) > $S/ledger.log 2>&1
python3 -I tools/decomp/deck/unverified.py $ALL out/ledger.tsv out/unverified.txt >> $S/ledger.log 2>&1
# PHYS_ONLY=1 (8 Dec, the user: physics/handling only): checks enable only unverified functions in the physics tree
# (physics_cov.py PHYS_TREE), so the check runs carry no other functions' overhead
if [ "${PHYS_ONLY:-}" = 1 ]; then
  PHYS_TREE=$S/phystree.txt python3 -I tools/decomp/physics_cov.py out/unverified.txt > /dev/null
  # plus the substep's functions from the call trace (stepfns.txt, calltrace.py): 92 of its 235 are reached only through
  # virtual calls, which the static tree misses (8 Dec)
  [ -f $S/stepfns.txt ] && sort -u $S/phystree.txt $S/stepfns.txt -o $S/phystree.txt
  grep -xFf $S/phystree.txt out/unverified.txt > out/unverified.phys && mv out/unverified.phys out/unverified.txt
  # not the ones that already differ on this same code (the ledger only has evidence of unchanged bodies): they can't
  # be kept and they contaminate the others' checks (11 Dec: 82665D18 13% wrong among them, 0 alone). A lifter change
  # gives a body a new hash, and it comes back
  awk -F'\t' 'NR>1 && $3>0 {print $1}' out/ledger.tsv > $S/failing.txt
  grep -vxFf $S/failing.txt out/unverified.txt > out/unverified.phys && mv out/unverified.phys out/unverified.txt
  echo "$(date +%H:%M) round: PHYS_ONLY: $(wc -l < out/unverified.txt) unverified physics functions" >> $S/progress.md
fi
# CLEAN_SET=<file> (10 Dec): a clean recheck: the checks enable the kept base and these candidates only, not every
# unverified function: unverified callers fed 82665D18 inputs the game never makes (13% wrong in rounds, 0 of 16,384
# with only the kept set around it). Pair with LEDGER_FORGET=<the same file> so their old failures don't count
if [ -n "${CLEAN_SET:-}" ]; then
  sort -u ${KEEP_BASE:?CLEAN_SET needs KEEP_BASE} $CLEAN_SET > out/unverified.txt
  echo "$(date +%H:%M) round: CLEAN_SET: checks enable the kept base + $(wc -l < $CLEAN_SET) candidates ($(wc -l < out/unverified.txt))" >> $S/progress.md
fi
P "$(tail -2 $S/ledger.log | paste -sd' ')"
RACES="race race3 race7 drive5 hvar hd5 hd2c3 aero aerowing crace cevent exhib exA exB"  # aero: a car with downforce (6 Dec: both race cars have none)
(
  export FM2_LIFT_ENABLE="Z:$(printf %s "$D/out/unverified.txt" | tr / '\\')"
  # PHYS_ONLY: physics runs in races only, so the menu/garage/paint routes are skipped (8 Dec: they cost ~40 min)
  if [ "${PHYS_ONLY:-}" = 1 ]; then tools/decomp/deck/routes.sh check _a $RACES trial >> $S/round_checks.log 2>&1
  else tools/decomp/deck/routes.sh check _a >> $S/round_checks.log 2>&1; fi
  echo "$(date +%H:%M) round: checks _a done: $(ls out/check_*_a.tsv | wc -l) files" >> $S/progress.md
  # the second race pass only once per lift set (7 Dec, the user: a repeat pass on an unchanged set added ~0, round 73);
  # PASS_B=1 forces it, PASS_B=0 skips it
  SETID=$(cat $ALL/lift_*.cpp | md5sum | cut -c1-16)
  if [ "${PASS_B:-}" = 1 ] || { [ "${PASS_B:-}" != 0 ] && ! grep -qx "$SETID" $S/passb_sets.txt 2>/dev/null; }; then
    tools/decomp/deck/routes.sh check _b $RACES >> $S/round_checks.log 2>&1
    echo "$SETID" >> $S/passb_sets.txt
    echo "$(date +%H:%M) round: checks _b (races) done: $(ls out/check_*_b.tsv | wc -l) files" >> $S/progress.md
  else
    echo "$(date +%H:%M) round: checks _b skipped (this set had its second race pass)" >> $S/progress.md
  fi
)
echo "$ALL:out/check-before$((TAG + 1))/check_*_[ab].tsv" > $S/ledger_this.txt  # (where this round's files will be archived)
python3 -I tools/decomp/ledger.py $ALL out/ledger.tsv $(cat $S/ledger_rounds.txt) "$ALL:out/check_*_[ab].tsv" > $S/ledger.log 2>&1
P "$(tail -1 $S/ledger.log)"
LEDGER=out/ledger.tsv
if [ "${PHYS_ONLY:-}" = 1 ]; then  # keep: the last good kept set (KEEP_BASE, a list) plus the physics tree only
  sort -u ${KEEP_BASE:?PHYS_ONLY needs KEEP_BASE} $S/phystree.txt > $S/allow$TAG.txt
  awk 'NR==FNR{a[$1]=1;next} FNR==1||($1 in a)' $S/allow$TAG.txt out/ledger.tsv > $S/ledger$TAG.tsv; LEDGER=$S/ledger$TAG.tsv
fi
distrobox enter regpu -- env LIFT_ROOT="$D" LIFT_LOGGED_INDIRECT=${LIFT_LOGGED_INDIRECT:-1} LIFT_UNREAD_VOID="${LIFT_UNREAD_VOID:-}" python3 -I $S/lifter/lift.py $INFO/info.jsonl --keep $LEDGER > $S/round_keep.log 2>&1
P "keep: $(tail -1 $S/round_keep.log | cut -c1-120)"
echo " $(cat $S/ledger_this.txt)" >> $S/ledger_rounds.txt  # later rounds count this one's files where they'll be archived
rm -rf out/lift-kept$TAG; cp -a out/lift out/lift-kept$TAG
distrobox enter regpu -- cmake --build build/deck-tu-kept --target fm2 >> $S/round_build.log 2>&1 || { P "FAILED kept build"; exit 1; }
# the gates measure speed: under the Deck's full 15 W they mean nothing (21 Dec: a 4 W TDP limit from Steam's
# slider, even plain never reached its race in time). Then the round ends after the kept build; keepgates.sh later
CAP=$(cat /sys/class/hwmon/hwmon*/power1_cap 2>/dev/null | sort -n | tail -1)
if [ -n "$CAP" ] && [ "$CAP" -lt 15000000 ] && [ "${GATES_ANYWAY:-}" != 1 ]; then
  grep -oh 'lifted_[0-9A-F]*' out/lift/lift_*.cpp | sed 's/lifted_//' | sort -u > $S/kept$TAG.txt
  P "gates SKIPPED: TDP limit $((CAP / 1000000)) W (keepgates.sh when it's 15 W)"; P "DONE"; exit 0
fi
P "racestart: $(tools/decomp/deck/racestart.sh build/deck-tu-kept/fm2.exe)"
grep -oh 'lifted_[0-9A-F]*' out/lift/lift_*.cpp | sed 's/lifted_//' | sort -u > $S/kept$TAG.txt
# the tourshot: a new vinyl layer's colour can drift with run timing (white 134 usually; purple 60 once, 4 Dec, not
# reproducible): bad only if a second try is bad too
TS(){ BISECT_BASE=$S/kept$TAG.txt timeout 400 python3 -I tools/decomp/deck/bisect.py build/deck-tu-kept/fm2.exe $S/kept$TAG.txt tourshot "$S/cpaint_stop.txt:TU-career:450,240,610,360:70" 2>&1 | head -1; pkill -f "deck/bisect.py build"; sleep 2; }
T1=$(TS); case "$T1" in *BAD*) T1="$T1; retry: $(TS)";; esac
P "tourshot: $T1"
for g in "racefreeze 40:3600" "raceshot 32:480,640,800,710:50"; do P "$g: $(BISECT_BASE=$S/kept$TAG.txt python3 -I tools/decomp/deck/bisect.py build/deck-tu-kept/fm2.exe $S/empty.txt ${g} 2>&1 | head -1)"; done
# racefps: 15-16k frames now and then with a set that runs ~9k on retry and in a bisect (74r, 77: 7-8 Dec): BAD
# only if a second try is BAD too
RF(){ BISECT_BASE=$S/kept$TAG.txt python3 -I tools/decomp/deck/bisect.py build/deck-tu-kept/fm2.exe $S/empty.txt racefps 30:120:9800 2>&1 | head -1; }
F1=$(RF); case "$F1" in *BAD*) F1="$F1; retry: $(RF)";; esac
P "racefps: $F1"
tools/decomp/deck/ab.sh 4 build/deck-tu-kept/fm2.exe build/deck-tu/fm2.exe > $S/ab$TAG.log 2>&1
P "ab: $(awk '{print $1,$2}' $S/ab$TAG.log | paste -sd' ')"
P "DONE"
