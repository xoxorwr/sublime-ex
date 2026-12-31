#!/bin/bash
# Splits inside the panel: by dragging tabs, resizing, moving between groups, from and to the editor.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.5}"; import -window root "$s/$1.png"; }
drag() { xdotool mousemove "$1" "$2"; sleep .15; xdotool mousedown 1; for i in $(seq 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .02; done; sleep .2; [ -z "${5:-}" ] || shot "$5" .1; xdotool mouseup 1; sleep .7; }
run() { xdotool type "$1"; xdotool key Return; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.5
run "x=first"; xdotool mousemove 319 333 click 1; sleep 1.2; run "x=second"; sleep .3
drag 360 333 770 460 01-right; run 'echo $x'; shot 02-side-by-side
xdotool mousemove 300 450 click 1; sleep .2; run 'echo $x'; shot 03-left-has-focus
drag 478 450 600 450; run 'stty size'; shot 04-line-moved
xdotool mousemove 723 333; drag 210 333 700 560 05-below; shot 06-one-column
run 'echo $x'; drag 210 455 480 200; shot 07-one-in-the-editor
drag 590 44 200 480 08-back-to-the-left; run 'echo $x'; shot 09-left-again
xdotool key alt+shift+F12; sleep .6; xdotool key alt+shift+F12; shot 10-hidden-and-shown
run exit; shot 11-exit-joins 1.2
run 'echo $x'; run exit; shot 12-closed 1.2
