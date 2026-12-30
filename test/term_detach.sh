#!/bin/bash
# Drags a terminal from the panel into the editor, to another pane, and back.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
drag() { xdotool mousemove "$1" "$2"; sleep .15; xdotool mousedown 1; for i in $(seq 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .02; done; sleep .2; [ -z "${5:-}" ] || shot "$5" .1; xdotool mouseup 1; sleep 1; }
run() { xdotool type "$1"; xdotool key Return; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.5
run "x=kept; sleep 0.1; echo one"; xdotool mousemove 319 333 click 1; sleep 1.2; run "echo two"; sleep .3
drag 210 333 760 200 1-out; shot 2-in-a-split
run 'echo $x'; shot 3-same-shell
drag 210 333 330 150 4-second-out; shot 5-second
run "exit"; shot 6-exited 1.2
drag 545 44 400 590 7-back; shot 8-in-the-panel
run 'echo $x again'; shot 9-same-shell
drag 210 333 300 44; shot a-in-the-tab-bar
xdotool mousemove 319 333; drag 590 44 740 300; run 'echo split again'; shot b-split-again
