#!/bin/bash
# The Run tab: a crash, threads and pausing, gdb, a watch, and closing the terminal of a paused program. Needs FOLDER with those targets.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 150 44; click 324 103; shot 1-crash 3.5
xdotool key F5; shot 2-ended 2
click 324 125; sleep 3; xdotool key F5; shot 3-threads 1.5
click 636 337; shot 4-closed 1.5                  # the terminal of the paused program
click 324 147; sleep 3; xdotool key F5; shot 5-gdb 2.5
xdotool key shift+F5; shot 6-stopped 2.5
