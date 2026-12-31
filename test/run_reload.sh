#!/bin/bash
# Breakpoints when another program changes the file: lines added above, the line indented, the line gone. Needs FOLDER with a.c of 40 different lines.
s=${SHOTS:?}; mkdir -p "$s"; f=$FOLDER/a.c
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
xdotool mousemove 131 44 click 1; sleep .4
for l in 5 9; do xdotool key ctrl+p; sleep .5; xdotool type "a.c:$l"; sleep .5; xdotool key Return; sleep .7
xdotool key ctrl+shift+p; sleep .5; xdotool type "Toggle Breakpoint"; sleep .5; xdotool key Return; sleep .4; done; shot 1-5_and_9
sed -i '1i // new\n// new too\n// and more' $f; shot 2-8_and_12 2
sed -i '8s/^/        /; 12d' $f; shot 3-8_and_12 2
xdotool key ctrl+Home; xdotool key Return; shot 4-9_and_13 1
