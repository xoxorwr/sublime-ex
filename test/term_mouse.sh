#!/bin/bash
# tmux's menu: opens on a right press and closes with its release. A low panel cuts it off.
# Then a right click on a terminal tab, which does nothing, and a middle click, which closes it.
s=${SHOTS:?}; mkdir -p "$s"; tm="tmux -L stmodmouse$$"
shot() { sleep .6; import -window root "$s/$1.png"; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.5
xdotool type "$tm -f /dev/null new '$tm set -g mouse on; exec bash'"; xdotool key Return; sleep 1.2
xdotool mousemove 400 420; sleep .2; xdotool mousedown 3; shot 1-small; xdotool mouseup 3
xdotool mousemove 500 318; sleep .2; xdotool mousedown 1; xdotool mousemove 500 250; xdotool mousemove 500 110; xdotool mouseup 1; sleep .8
xdotool mousemove 400 200; sleep .2; xdotool mousedown 3; shot 2-tall
xdotool mousemove 420 300; sleep .2; shot 3-moved; xdotool mouseup 3; sleep .3; $tm kill-server; sleep .4
xdotool mousemove 220 130 click 3; shot 4-tab-right-click; xdotool click 2; shot 5-tab-middle-click
