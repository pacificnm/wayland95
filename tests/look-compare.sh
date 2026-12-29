#!/bin/bash
# Two folders of pictures from tests/look.sh, compared pixel by pixel:
#   tests/look-compare.sh BEFORE AFTER [DIFFERENCES-FOLDER]
# Two runs of the same build aren't quite the same: the software renderer
# rounds a few pixels in each picture a step or two of 255 up or down. So
# pixels up to 3/255 off are only counted; anything more is a difference.
# Exit status 0 only if every picture is there twice with none of those.
set -u
before=$1; after=$2; out=${3:-}
[ -n "$out" ] && mkdir -p "$out"
status=0; same=0; close=0
count() { magick compare ${2:+-fuzz "$2"} -metric AE "$a" "$b" "$1" 2>&1 >/dev/null | awk '{print $1}'; }
for a in "$before"/*.png; do
    name=$(basename "$a"); b=$after/$name
    [ -f "$b" ] || { echo "MISSING  $name"; status=1; continue; }
    diff=null:; [ -n "$out" ] && diff=$out/$name
    n=$(count null: ""); m=0
    [ "$n" = 0 ] || m=$(count "$diff" 1.2%)
    if [ "$m" != 0 ]; then echo "DIFFERS  $name: $m pixels"; status=1
    else [ -n "$out" ] && rm -f "$out/$name"
         if [ "$n" = 0 ]; then same=$((same + 1)); else close=$((close + 1)); echo "rounding $name: $n pixels by 3/255 at most"; fi
    fi
done
for b in "$after"/*.png; do [ -f "$before/$(basename "$b")" ] || { echo "EXTRA    $(basename "$b")"; status=1; }; done
echo "$same exactly the same, $close but for rounding"
exit $status
