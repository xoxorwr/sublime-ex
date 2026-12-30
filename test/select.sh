#!/bin/bash
# Needs FOLDER with "needle" in it. Colors, then selecting text in the query field.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 80 44; xdotool type --delay 30 needle; sleep .9; shot 1results
xdotool key shift+Left shift+Left shift+Left; sleep .3; shot 2shiftleft          # "dle" selected
xdotool type X; sleep .3; shot 3replaced                                        # neeX
xdotool key Home shift+End; xdotool type 'one needle'; xdotool key ctrl+shift+Left; sleep .8; shot 4word
xdotool mousemove 60 82 mousedown 1; sleep .1; xdotool mousemove 30 82; sleep .1; xdotool mousemove 28 82 mouseup 1; sleep .2
xdotool key BackSpace; sleep .8; shot 5dragged
xdotool key shift+Right shift+Right; sleep .3; shot 6shiftright                 # "ne" selected
xdotool key ctrl+x; sleep .4; xdotool key End ctrl+v; sleep .9; shot 7cutpaste   # edlene
