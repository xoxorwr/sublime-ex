#!/bin/bash
# The Run tab without a debugger: running twice, a failing build, a missing debugger, editing the targets. Needs FOLDER with those targets.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
row() { click $1 $((176 + 22 * $2)); }   # a target, or a variable while paused, from 0
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 95 44; xdotool mousemove 300 176 click --repeat 2 --delay 80 1; shot 1-run 1    # a double click: runs once
row 300 0; shot 2-twice 1.5
xdotool key shift+F5; sleep 1; xdotool key shift+F5; shot 3-stopped 1.5
row 300 1; shot 4-fails 1.5
row 324 2; shot 5-missing 1
click 324 146; shot 6-edit 1.2
