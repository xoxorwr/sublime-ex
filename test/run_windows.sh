#!/bin/bash
# The Run tab in two windows with different projects: each has its own breakpoints and program.
# Needs FOLDER with app.d and a target, and a plugin that opens a second window with other.d and a target.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
front() { xdotool windowraise $1; xdotool windowfocus $1; sleep .8; }
point() { xdotool key ctrl+p; sleep .7; xdotool type "$1"; sleep .7; xdotool key Return; sleep .8; xdotool key ctrl+shift+p; sleep .5; xdotool type "breakpoint"; sleep .5; xdotool key Return; sleep .5; }
sleep 2
ids=($(xdotool search --onlyvisible --name 'Sublime Text' | sort -n)); echo "windows ${ids[*]}" > $s/ids
A=${ids[0]}; B=${ids[1]}
xdotool windowmove $B 0 0; xdotool windowsize $B 800 600; sleep .5
for w in $A $B; do front $w; click 125 44; done
front $A; point app.d:5; shot 1-a
front $B; point other.d:6; shot 2-b
xdotool key F5; shot 3-b-paused 5
front $A; shot 4-a-meanwhile
xdotool key F5; shot 5-a-paused 5
front $B; shot 6-b-again
xdotool key F10; shot 7-b-step 1; xdotool key shift+F5; shot 8-b-stopped 2
front $A; shot 9-a-still
