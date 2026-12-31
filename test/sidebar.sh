#!/bin/bash
# Needs FOLDER. Opens Search, types, returns to Files, clicks a.txt, hides the side bar.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
shot start
xdotool mousemove 57 44; sleep .2; xdotool click 1; sleep .5; shot search
xdotool type --delay 60 'aB1'; xdotool key BackSpace Left Return Escape ctrl+a; sleep .3
xdotool mousemove 19 44; sleep .2; xdotool click 1; sleep .5
xdotool mousemove 75 155 click 1; sleep .7; shot files
xdotool key ctrl+k ctrl+b; sleep .8; shot hidden
