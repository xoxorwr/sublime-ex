#!/bin/bash
# The Run tab: a crash, threads and pausing, gdb, a watch, and closing the terminal of a paused program. Needs FOLDER with those targets.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
row() { click $1 $((176 + 22 * $2)); }   # a target, or a variable while paused, from 0
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 95 44; row 324 0; shot 1-crash 3.5
xdotool key F5; shot 2-ended 2
row 324 1; sleep 3; xdotool key F5; shot 3-threads 1.5
click 636 337; shot 4-closed 1.5                  # the terminal of the paused program
row 324 2; sleep 3; xdotool key F5; shot 5-gdb 2.5
xdotool key shift+F5; shot 6-stopped 2.5
