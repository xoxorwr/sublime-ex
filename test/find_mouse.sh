#!/bin/bash
# The find box with the mouse: fields, options, arrows, replace, tooltip, find in selection, close. Bindings as in find.sh.
shot() { import -window root "$SHOTS-$1.png"; }
key() { xdotool key --delay 60 "$@"; sleep .3; }
type() { xdotool type --delay 40 "$1"; sleep .5; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 230 44 click 1; sleep .4; key ctrl+Home ctrl+f; type void
click 655 87; click 630 87; click 630 87; shot arrows
click 292 87; shot expanded
xdotool mousemove 310 87 mousedown 1; sleep .1; for x in 315 325 340; do xdotool mousemove $x 87; sleep .05; done; xdotool mouseup 1; sleep .2; shot dragged
click 310 114; type nothing; shot replace_field
xdotool mousemove 480 87; sleep .9; shot tooltip
click 230 300; xdotool key End; type X; shot typed_in_text
key ctrl+z F3; shot f3
key shift+F3 Escape; shot escaped
key ctrl+Home Down Down Down Down Down Down Down Down shift+Down shift+Down shift+Down shift+Down shift+Down shift+Down shift+Down ctrl+f alt+l ctrl+a; type void; shot within
key ctrl+alt+Return; shot within_all
key alt+l; shot without
click 705 87; shot closed
