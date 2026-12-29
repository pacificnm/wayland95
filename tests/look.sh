#!/bin/bash
# Every picture of tests/run.sh's look suites, the suites side by side:
#   [BUILD=folder] [LOOK_SKIN=skin] tests/look.sh FOLDER
# Then tests/look-compare.sh BEFORE AFTER.
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"; LOOK_DIR=$(cd "$1" && pwd); export LOOK_DIR
suites=(look lookprograms lookapps1 lookapps2 lookcontrol)
[ -n "${LOOK_SKIN:-}" ] || suites+=(lookschemes) # (the schemes are Windows 95's)
for s in "${suites[@]}"; do "$HERE/run.sh" "$s" >"$LOOK_DIR/$s.log" 2>&1 & done
wait
echo "$(ls "$LOOK_DIR"/*.png | wc -l) pictures in $LOOK_DIR"
