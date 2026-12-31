#!/bin/bash
# Ctrl+click on a path, then a split by dragging, with the panel open; search takes and gives keys.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2
xdotool type "clear; echo ./main.c:12:5: error"; xdotool key Return; sleep .4
xdotool keydown ctrl; xdotool mousemove 190 360 click 1; xdotool keyup ctrl; shot 1-opened 1
xdotool mousemove 230 44 mousedown 1; for i in $(seq 20); do xdotool mousemove $((230 + i * 27)) $((44 + i * 7)); sleep .02; done; shot 2-dragging .3
xdotool mouseup 1; shot 3-split 1.2
xdotool mousemove 57 44 click 1; sleep .4; xdotool type "needle"; shot 4-search
xdotool mousemove 400 450 click 1; sleep .3; xdotool type "echo back"; shot 5-terminal
