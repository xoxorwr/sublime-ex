#!/bin/bash
# Sticky scroll: wheel, caret up, a click on a line. Needs FOLDER with src.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
key() { xdotool key "$@"; sleep .35; }
key ctrl+p; xdotool type --delay 50 "sidebar.c"; sleep .5; key Return; sleep 1
key ctrl+g; xdotool type 200; sleep .2; key Return; shot 1-deep 1
xdotool mousemove 600 300; for i in 1 2 3; do xdotool click 5; done; shot 2-wheel
for i in $(seq 30); do xdotool key Up; sleep .03; done; shot 3-up
xdotool mousemove 500 70 click 1; shot 4-clicked
