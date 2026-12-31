#!/bin/bash
# Building with Sublime's own keys: ctrl+b, its list, building again meanwhile, and while a program runs.
# Needs FOLDER with a copy of test/game, and f1 bound to open_project_or_workspace with its project file.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
k() { xdotool key "$@"; sleep .5; }
xdotool mousemove 149 300 mousedown 1; for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
sed -i 's/"cc -g -o client/"echo slow; sleep 1; cc -g -o client/' $FOLDER/game.sublime-project
k F1; sleep 1.5; k ctrl+p; xdotool type server.c; sleep .4; k Return; click 95 44
k ctrl+b; shot 1-list; xdotool type client; sleep .3; k Return; shot 2-built 2.2
k F5; shot 3-debugs_server 3
k ctrl+b; shot 4-built_while_it_runs 2.2
k shift+F5; sleep 1; k shift+F5; sleep .5
k ctrl+b; shot 5-slow 0; k ctrl+b; shot 6-again 2.5
k ctrl+shift+b; xdotool type server; sleep .3; k Return; shot 7-other 1.2
click 276 125; shot 8-hammer 2.2
click 300 103; sleep 1; click 14 113; click 276 136; shot 9-hammer_while_it_runs 1.2
k shift+F5; sleep .6; k shift+F5; click 276 125; click 276 103; shot 10-two_at_once 0; sleep 1.5
click 276 125; shot 11-building 0; k shift+F5; shot 12-stopped .5
click 276 125; click 300 125; shot 13-run_during_its_build 2.5
