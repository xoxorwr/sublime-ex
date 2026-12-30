#!/bin/bash
# Needs FOLDER with "needle" in it. Widens the side bar, then uses the search view.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 80 44
xdotool type --delay 30 'needlex'; xdotool key BackSpace; sleep .9; shot tree
click 319 107; xdotool type --delay 30 '*.c'; sleep .8; shot include
click 297 44; shot list                                  # list view
click 100 300 5; click 100 300 5; shot scrolled
click 321 44 1 .5; shot collapsed
xdotool key ctrl+a; click 60 300; shot open
