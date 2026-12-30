#!/bin/bash
# Side bar showing Open Files (run with FOLDER and OPEN_FILES=1): split, move tabs both ways, close the
# pane, switch side bar tabs. The tree's rows change shape at every step.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
drag() {
  xdotool mousemove $1 $2; sleep .2; xdotool mousedown 1; sleep .2
  for i in $(seq 1 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .03; done
  sleep .3; xdotool mouseup 1; sleep 1.2
}
sleep 1; shot 1open
drag 230 45 780 300; shot 2right        # first tab to a new right pane
drag 540 45 300 540; shot 3bottom       # and from there to the bottom left
xdotool mousemove 80 44 click 1; sleep .4; xdotool mousemove 25 44 click 1; sleep .4; shot 4end
