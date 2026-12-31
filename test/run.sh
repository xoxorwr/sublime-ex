#!/bin/bash
# The Run tab: a breakpoint, debugging, stepping, a second program. Needs FOLDER with server.c and client.c first.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 150 44; shot 1-tab
xdotool key ctrl+p; sleep .4; xdotool type "server.c:9"; sleep .4; xdotool key Return; sleep .8
xdotool key ctrl+shift+p; sleep .4; xdotool type "Toggle Breakpoint"; sleep .4; xdotool key Return; shot 3-point
xdotool key F5; shot 4-starting 1; shot 5-paused 3.5
xdotool key F10; shot 6-step 1; xdotool key F10; shot 7-step 1
xdotool key F5; shot 8-again 1.5
xdotool key shift+F5; shot 9-stopped 2.5
