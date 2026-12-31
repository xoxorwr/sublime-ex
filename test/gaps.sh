#!/bin/bash
# MY_THEME=1 and a throwaway git FOLDER with "needle" in it. Git letters, $1 preview, preserve case, replace, undo, history.
# EDITED=1: a file changes between replace and undo. Copies FOLDER to $SHOTS.replaced and $SHOTS.undone.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 57 44; xdotool type --delay 30 needle; sleep 1.2; shot 1git
click 316 82; click 60 82; xdotool key ctrl+a; xdotool type --delay 30 'n(ee)dle'; sleep .5
click 12 82; xdotool type --delay 30 'x$1-pin'; sleep 1.2; shot 2preview
click 290 112; sleep .5; shot 3keepcase
click 319 112 1 1; click 335 104 1 1.8; shot 4replaced; cp -a "$FOLDER" "$SHOTS.replaced"
[ -z "${EDITED:-}" ] || echo 'my later edit' >> "$FOLDER/notes.md"
xdotool mousemove 262 187; sleep .7; shot 5hover; xdotool click --repeat 2 --delay 60 1; sleep 1.8; shot 6undone; cp -a "$FOLDER" "$SHOTS.undone"
xdotool key Return; click 60 82; xdotool key ctrl+a; xdotool type --delay 30 other; xdotool key Return; sleep .5
xdotool key Up; sleep 1; shot 7history; xdotool key Down; sleep .8; shot 8newer
