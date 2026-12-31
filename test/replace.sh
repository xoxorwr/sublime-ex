#!/bin/bash
# Needs a throwaway FOLDER with "needle" in it: replaces it on disk with a regex.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
if [ -n "${DIRTY:-}" ]; then  # leave unsaved edits in the first file, a.txt
  click 57 44; xdotool type needle; sleep .8; xdotool mousemove 100 180; xdotool click --repeat 2 --delay 80 1; sleep 1; xdotool type 'edited '; sleep .3
  click 57 44; xdotool key ctrl+a
else click 57 44; fi
click 316 82; click 12 82; click 60 82; xdotool key ctrl+a
xdotool type --delay 30 'n(ee)dle'; xdotool key Tab; xdotool type --delay 30 'X$1-pin'; sleep .9; shot before
click 319 112 1 1; shot confirm
click 335 104 1 1.5; shot after  # the dialog's Replace button
