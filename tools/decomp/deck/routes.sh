#!/bin/bash
# Steam Deck: the decomp routes, as coverage runs or as lifted check runs.
#   routes.sh cov [route...]          build/deck-tu-cov, each route's coverage into out/cov_<route>.tsv
#   routes.sh check <tag> [route...]  build/deck-tu-lift with FM2_DECOMP_CHECK=lift -> out/check_<route><tag>.tsv
#   routes.sh list
# Without route names: all of them. Menu tours (FM2_TOUR, the button routes of fx/checks_routes.py) play on a copy
# of the TU profile (TU-run), since a run killed while the game saves loses the save.
set -u
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"; D="$(cd "$HERE/../../.." && pwd)"
PROFILES="${FM2_PREFIX:-$HOME/.local/share/fm2-regpu/prefix}/pfx/drive_c/users/steamuser/Documents/fm2/profiles"
tour() { python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import checks_routes; print(checks_routes.ROUTES[sys.argv[2]])' "$HERE/../fx" "$1"; }
# name | seconds (a tour quits by itself before that) | fm2 arguments | tour name
ROUTES='title|70||
race|150|--racenow=race=0,ai=1|
race3|150|--racenow=race=3,ai=1|
race7|150|--racenow=race=7,ai=1|
drive5|150|--racenow=race=5|
menus|240||menus
options|240||options
career|300||career
trial|260||trial
newcareer|200||newcareer'
MODE=${1:-list}; shift || true
if [ "$MODE" = list ]; then echo "$ROUTES"; exit 0; fi
TAG=""; if [ "$MODE" = check ]; then TAG=$1; shift; fi
WANT=" $* "
echo "$ROUTES" | while IFS='|' read -r name secs args tourname; do
  [ "$WANT" != "  " ] && [ "${WANT#* $name }" = "$WANT" ] && continue
  echo "=== $name"
  unset FM2_TOUR FM2_PROFILE
  if [ -n "$tourname" ]; then
    export FM2_TOUR="$(tour "$tourname")" FM2_PROFILE=TU-run
    rm -rf "$PROFILES/TU-run"; [ -d "$PROFILES/TU" ] && cp -a "$PROFILES/TU" "$PROFILES/TU-run"
  fi
  if [ "$MODE" = cov ]; then
    "$HERE/route.sh" "$D/build/deck-tu-cov/fm2.exe" "$secs" "cov_$name" $args < /dev/null | grep -v "large read" | tail -6
  else
    "$HERE/check.sh" "$secs" "$name$TAG" $args < /dev/null | tail -8
  fi
done
