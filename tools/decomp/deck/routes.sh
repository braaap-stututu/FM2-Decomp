#!/bin/bash
# Steam Deck: the decomp routes, as coverage runs or as lifted check runs.
#   routes.sh cov [route...]          build/deck-tu-cov, each route's coverage into out/cov_<route>.tsv
#   routes.sh check <tag> [route...]  build/deck-tu-lift with FM2_DECOMP_CHECK=lift -> out/check_<route><tag>.tsv
#   routes.sh list
# Without route names: all of them. Menu tours (FM2_TOUR, the button routes of fx/checks_routes.py) play on a copy
# of the TU profile (TU-run), since a run killed while the game saves loses the save. The career routes start from
# TU-career, a TU copy with a career (made by hand on 30 Nov; back it up, the routes need it); crace from TU-career2
# (TU-career after one career race a hired driver finished, 1 Dec; backup ~/fm2-profiles-backup).
set -u
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"; D="$(cd "$HERE/../../.." && pwd)"
PROFILES="${FM2_PREFIX:-$HOME/.local/share/fm2-regpu/prefix}/pfx/drive_c/users/steamuser/Documents/fm2/profiles"
tour() { python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import checks_routes; print(checks_routes.ROUTES[sys.argv[2]])' "$HERE/../fx" "$1"; }
# hvar/hd5/hd2c3 (2 Dec, physics first): damage, tyre/fuel wear, no ABS/TCS/STM; hd* are driven by auto-drive
# (player input: the Drivatar code learns from it), hvar by the game's AI.
# name | seconds (a tour quits by itself before that) | fm2 arguments | tour name | profile copied to TU-run (TU)
ROUTES='title|70||
race|330|--racenow=race=0,ai=1|
race3|330|--racenow=race=3,ai=1|
race7|330|--racenow=race=7,ai=1|
drive5|330|--racenow=race=5|
hvar|330|--racenow=race=0,ai=1,damage=2,wear=1,assists=0|
hd5|330|--racenow=race=5,damage=2,wear=1,assists=0|
hd2c3|330|--racenow=race=2,class=3,damage=2,wear=1,assists=0|
aero|330|--racenow=race=0,ai=1,class=9,car=415,damage=2|
aerowing|330|--racenow=race=0,ai=1,class=8,car=501,damage=2|
menus|300||menus
options|240||options
career|300||career
trial|320||trial
newcareer|260||newcareer
cgarage|360||cgarage|TU-career
cupgrade|360||cupgrade|TU-career
cpaint|360||cpaint|TU-career
cevent|360||cevent|TU-career
crace|640||crace|TU-career2
exhib|360||exhib|TU-career
exA|480||exA|TU-career
exB|480||exB|TU-career'
MODE=${1:-list}; shift || true
if [ "$MODE" = list ]; then echo "$ROUTES"; exit 0; fi
TAG=""; if [ "$MODE" = check ]; then TAG=$1; shift; fi
WANT=" $* "
echo "$ROUTES" | while IFS='|' read -r name secs args tourname base; do
  [ "$WANT" != "  " ] && [ "${WANT#* $name }" = "$WANT" ] && continue
  echo "=== $name"
  unset FM2_TOUR FM2_PROFILE
  if [ -n "$tourname" ]; then
    export FM2_TOUR="$(tour "$tourname")" FM2_PROFILE=TU-run
    rm -rf "$PROFILES/TU-run"; [ -d "$PROFILES/${base:-TU}" ] && cp -a "$PROFILES/${base:-TU}" "$PROFILES/TU-run"
  fi
  if [ "$MODE" = cov ]; then
    "$HERE/route.sh" "$D/build/deck-tu-cov/fm2.exe" "$secs" "cov_$name" $args < /dev/null | grep -v "large read" | tail -6
  else
    # --racenow runs: no nested checks. With them the check build's race load deadlocks (every loader thread waits
    # on an event, 1 Dec), so those check runs never reached the race: 12 of 749 race-only functions checked, 542 now
    # (Some race-now check runs still stay on the loading screen for good: 4 of 7 race routes in one pass, 7 of 7 in the
    # next with FM2_RACENOW_WAIT=150, so not that. Every thread in an ordinary wait; not understood, 2 Dec.)
    # and no checks until 40 s after boot (FM2_LIFT_CHECK_DELAY, lift.cpp): the more functions the load checked, the
    # more often it stalled (1 of 6 race routes raced in round 43, 3 of 4 in round 40)
    case "$args" in --racenow*) export FM2_LIFT_NESTED=0 FM2_LIFT_CHECK_DELAY=${ROUTES_CHECK_DELAY:-40} ;; *) unset FM2_LIFT_NESTED FM2_LIFT_CHECK_DELAY ;; esac
    # race-now routes check every call up to 16,384 (FM2_LIFT_MAX_CALLS): per-frame physics passed 1,024 seconds in.
    # Not the menu-launched races: checking that much in the menus slowed them to 1-2 fps and they never reached the
    # race (round 48: exB 6 race-only functions against 476)
    case "$args" in --racenow*) export FM2_LIFT_MAX_CALLS=16384 ;; *) unset FM2_LIFT_MAX_CALLS ;; esac
    # altered-state checks (22 Dec, lift.cpp FuzzRun), and the rate of checks that goes with them, only there too
    F=${FM2_LIFT_FUZZ:-} RT=${FM2_LIFT_RATE:-}
    case "${ROUTES_FUZZ_ALL:-}$args" in 1*|--racenow*) ;; *) unset FM2_LIFT_FUZZ FM2_LIFT_RATE ;; esac  # ROUTES_FUZZ_ALL=1: on the menu routes too
    "$HERE/check.sh" "$secs" "$name$TAG" $args < /dev/null | tail -8
    [ -n "$F" ] && export FM2_LIFT_FUZZ=$F; [ -n "$RT" ] && export FM2_LIFT_RATE=$RT
  fi
done
