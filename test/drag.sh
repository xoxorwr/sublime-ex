#!/bin/bash
# Two columns, then drag the first tab to the right edge of the right pane.
bash "$(dirname "$0")/panes.sh"
xdotool mousemove 60 45; sleep .2
xdotool mousedown 1; sleep .2
for i in $(seq 1 20); do xdotool mousemove $((60 + i * 35)) $((45 + i * 13)); sleep .03; done
sleep .4
import -window root "${SHOT:-/dev/null}"
xdotool mouseup 1; sleep 1.5
import -window root "${SHOT_AFTER:-/dev/null}"
