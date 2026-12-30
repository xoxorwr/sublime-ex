#!/bin/bash
# A terminal in a tab: scrollbar, selection, tmux's menu, palette on top, its close button, tear-off.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
drag() { xdotool mousemove "$1" "$2"; sleep .15; xdotool mousedown 1; for i in $(seq 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .02; done; sleep .2; xdotool mouseup 1; sleep 1; }
run() { xdotool type "$1"; xdotool key Return; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.5
drag 210 333 480 200
run "seq 300; exec -a stmod-detached sleep 60"; sleep .5; drag 792 560 792 200; shot 1-scrolled
drag 200 100 300 160; xdotool key ctrl+shift+c; shot 2-selected
xdotool key ctrl+shift+p; sleep .8; xdotool mousemove 480 150 click 1; shot 3-clicked-in-the-palette; xdotool key Escape; sleep .3
pgrep -f stmod-detached | wc -l > "$s/alive"
drag 600 44 600 640; shot 4-torn-off 1
xdotool mousemove 500 640; sleep .3; shot 5
xdotool key alt+F4; sleep .5; shot 6; sleep .5
