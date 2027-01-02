#!/bin/bash
# The Run tab with gdb: a breakpoint, stepping, continuing to the end. Needs FOLDER with t.zig and one target.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
row() { click $1 $((176 + 22 * $2)); }   # a target, or a variable while paused, from 0
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 95 44; xdotool key ctrl+p; sleep .4; xdotool type "t.zig"; sleep .4; xdotool key Return; sleep .8
click 365 127; row 324 0; shot 1-paused 6
xdotool key F10; shot 2-step 1; xdotool key F5; shot 3-again 1.2
xdotool key F5; shot 4-ended 2.5
