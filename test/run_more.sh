#!/bin/bash
# The Run tab: a condition, a watched expression, a value on hover, restarting, and a program that is only run. Needs FOLDER with server.c and client.c.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
row() { click $1 $((176 + 22 * $2)); }   # a target, or a variable while paused, from 0
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 95 44; xdotool key ctrl+p; sleep .4; xdotool type "server.c"; sleep .4; xdotool key Return; sleep .8
click 365 222; xdotool mousemove 100 282; sleep .3; click 296 282; shot 1-condition .3
xdotool type "p->id == 2"; xdotool key Return; shot 2-conditional
row 324 0; shot 3-paused 3.5
click 324 296; xdotool type "p->health * 2"; xdotool key Return; shot 3b-watch 1
row 29 1; shot 4-parts .8
xdotool mousemove 450 185; sleep .2; xdotool mousemove 452 186; shot 5-hover 1.6
xdotool key ctrl+shift+F5; shot 6-restarted 5
