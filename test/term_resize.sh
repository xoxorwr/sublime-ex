#!/bin/bash
# Drags the top edge up and down, after a click below the prompt; a prompt of two lines must stay as it was.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep .6; import -window root "$s/$1.png"; }
drag() { xdotool mousemove 500 "$1"; sleep .1; xdotool mousedown 1; for y in $(seq "$1" "$3" "$2"); do xdotool mousemove 500 "$y"; sleep .015; done; xdotool mouseup 1; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.5; xdotool mousemove 500 520 click 1; shot 1-start
drag 318 150 -4; shot 2-taller
drag 150 480 4; shot 3-shorter
drag 480 300 -4; shot 4-middle
drag 300 570 6; drag 487 200 -6; shot 5-again
# Then the side bar, which changes the width, and the window.
wdrag() { xdotool mousemove "$1" 130; sleep .2; xdotool mousedown 1; for x in $(seq "$1" "$3" "$2"); do xdotool mousemove "$x" 130; [ -n "${4:-}" ] || sleep .008; done; xdotool mouseup 1; sleep .2; }
for _ in 1 2 3; do wdrag 150 600 6; wdrag 600 150 -6; done
shot 6-width
win=$(xdotool search --class sublime | tail -1)
for _ in 1 2 3 4; do for w in $(seq 800 -20 420) $(seq 420 20 800); do xdotool windowsize "$win" "$w" 600; done; done; shot 7-window
