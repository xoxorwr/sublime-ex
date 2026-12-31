#!/bin/bash
# Typing goes to the palette when it is opened from the search box, and to the box after a click in it. Results keep the keys while they are browsed.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
xdotool mousemove 80 44 click 1; sleep .5; xdotool type "panel"; xdotool key Return; sleep 1.2
xdotool key Down; sleep .2; xdotool key Down; sleep .4; xdotool key Down; sleep .4; xdotool key Down; shot 1-browsed 1
xdotool key ctrl+shift+f; xdotool mousemove 80 80 click 1; sleep .4
xdotool key ctrl+shift+p; sleep .6; xdotool type "bookm"; shot 2-palette
xdotool key Escape; sleep .4; xdotool mousemove 80 80 click 1; sleep .3; xdotool key ctrl+a; xdotool type "again"; shot 3-box
