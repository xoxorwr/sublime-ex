#!/bin/bash
# Nested splits squeezed as far as they go, in both directions: every prompt must stay as it was.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep .6; import -window root "$s/$1.png"; }
drag() { xdotool mousemove "$1" "$2"; sleep .15; xdotool mousedown 1; for i in $(seq 20); do xdotool mousemove $(($1 + ($3 - $1) * i / 20)) $(($2 + ($4 - $2) * i / 20)); sleep .02; done; sleep .15; xdotool mouseup 1; sleep .4; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.3
xdotool mousemove 319 333 click 1; sleep .9; xdotool mousemove 470 333 click 1; sleep .9
if [ "${1:-side}" = side ]; then drag 500 333 770 460; drag 360 333 440 460; else drag 500 333 480 560; drag 360 333 480 430; fi
for x in 200 400 700; do xdotool mousemove $x 560 click 1; sleep .1; done
shot 1-nested
if [ "${1:-side}" = side ]; then # outer line to the left and back, then the side bar
    for n in 1 2 3; do drag 477 520 160 520; shot 2-squeezed-$n; import -window root "$s/x.png"; x=$(magick "$s/x.png" -crop 640x1+156+520 +repage txt:- | awk -F'[,:]' '/srgb|gray/ && !/#303841/ {l=$1} END {print l+156}'); drag "$x" 520 477 520; done; shot 3-back
    drag 150 200 640 200; shot 4-side-bar; drag 640 200 150 200; shot 5-back
else
    for n in 1 2 3; do drag 500 318 500 560; shot 2-squeezed-$n; drag 500 487 500 318; done; shot 3-back
fi
