#!/bin/bash
# Ctrl+click on a file that is elsewhere in the project: it lists the two app.d, opens the only one.d. Needs FOLDER with those in subfolders.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2
xdotool type "clear; echo '[INFO] [ app.d:94 ] pack: 366 entries'; echo localhost:4000; echo ./src/one.d:30:2: x; echo gone.d:3"; xdotool key Return; sleep .5
hit() { xdotool keydown ctrl; xdotool mousemove $1 $2 click 1; xdotool keyup ctrl; }
hit 190 380; shot 1-not_a_file 1
hit 290 360; shot 2-listed 1.2
xdotool key Down; shot 3-second .8
xdotool key Return; shot 4-opened 1
hit 190 400; shot 5-only 1; hit 190 420; shot 6-missing .8
