#!/bin/bash
# Needs a throwaway FOLDER with "needle" in it (replaces one match). Mouse and keyboard tour of the search panel.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 80 44; xdotool type --delay 30 needle; sleep .9
xdotool mousemove 316 82; sleep .9; shot 01tooltip
click 319 107; shot 02details
click 319 107; click 12 82; xdotool type --delay 30 pin; sleep .3; xdotool mousemove 150 276; sleep .4; shot 03replacing
click 298 276; sleep 1.2; shot 04replacedone          # replace button of the hovered match
xdotool mousemove 150 298; sleep .2; click 321 298; shot 05dismissed
click 100 210 1 1; shot 06preview
sleep .4; xdotool click --repeat 2 --delay 80 1; sleep .8; shot 07opened
click 100 210; xdotool key Down Down Left; sleep .3; shot 08keys
click 297 44; shot 09list
click 321 44; shot 10collapsed
click 480 44; xdotool mousemove 620 53; xdotool click --repeat 2 --delay 80 1; sleep .4  # select a word in the file
xdotool key ctrl+shift+p; sleep .6; xdotool type 'search in project'; sleep .5; xdotool key Return; sleep 1.2; shot 11palette
