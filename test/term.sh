#!/bin/bash
# Tour of the terminal: glyphs, colors, tabs, selection, focus. Shots go to $SHOTS.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.5}"; import -window root "$s/$1.png"; }
xdotool mousemove 500 200 click 1; sleep .5
xdotool key alt+grave; sleep 1.5
xdotool type "sh $(cd "$(dirname "$0")" && pwd)/term_glyphs.sh"; xdotool key Return; shot 1-glyphs 1
xdotool mousemove 500 318; sleep .2; xdotool mousedown 1; xdotool mousemove 500 200; xdotool mousemove 500 100; xdotool mouseup 1; shot 2-resized 1
xdotool mousemove 170 172 mousedown 1; xdotool mousemove 300 174; xdotool mousemove 330 192; xdotool mouseup 1; shot 3-selected
xdotool key ctrl+shift+c; sleep .3; xdotool type "cat > ${s}/pasted; "; xdotool key Return; sleep .3
xdotool key ctrl+shift+v; sleep .4; xdotool key Return ctrl+d; sleep .4
xdotool key ctrl+shift+p; sleep .8; xdotool type "zzz"; shot 4-palette
xdotool key Escape; sleep .4; xdotool type "/*typed*/"; shot 5-back-in-editor
