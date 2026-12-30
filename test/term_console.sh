#!/bin/bash
# The console, then the find panel, open below the terminal. Bind f12 to the console.
s=${SHOTS:?}; mkdir -p "$s"
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2; xdotool mousemove 500 120 click 1; sleep .2
xdotool key F12; sleep 1; import -window root "$s/1-console.png"
xdotool key F12; sleep .5; xdotool mousemove 500 120 click 1; xdotool key ctrl+f; sleep .8; xdotool type "wild"; sleep .5; import -window root "$s/2-find.png"
