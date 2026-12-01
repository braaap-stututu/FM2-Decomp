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
# name | seconds (a tour quits by itself before that) | fm2 arguments | tour name | profile copied to TU-run (TU)
ROUTES='title|70||
race|330|--racenow=race=0,ai=1|
race3|330|--racenow=race=3,ai=1|
race7|330|--racenow=race=7,ai=1|
drive5|330|--racenow=race=5|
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
exhib|360||exhib|TU-career'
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
    case "$args" in --racenow*) export FM2_LIFT_NESTED=0 ;; *) unset FM2_LIFT_NESTED ;; esac
    "$HERE/check.sh" "$secs" "$name$TAG" $args < /dev/null | tail -8
  fi
done
