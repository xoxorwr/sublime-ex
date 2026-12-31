#!/bin/bash
# Needs FOLDER with "needle" in it. Include/exclude filters, then open a result.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 57 44
xdotool type --delay 30 needle; sleep .6
click 319 107; xdotool type --delay 30 '*.c'; sleep .8; shot include
xdotool key Tab; xdotool type --delay 30 'sub'; sleep .8; shot exclude
xdotool mousemove 100 287; xdotool click --repeat 2 --delay 80 1; sleep 1; shot opened
