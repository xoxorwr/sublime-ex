#!/bin/bash
# The side bar's tabs: their names on hover in each, narrow and wide.
s=${SHOTS:?}; mkdir -p "$s"
shot() { import -window root "$s/$1.png"; }
hover() { xdotool mousemove $1 47; sleep .1; xdotool mousemove $1 44; sleep .9; }
hover 57; shot 1-files; hover 95; shot 2-next_name
xdotool click 1; sleep .4; shot 3-run; hover 19; shot 4-back_name
xdotool mousemove 57 44 click 1; sleep .4; xdotool type needle; hover 95; shot 5-search
xdotool mousemove 149 300 mousedown 1; for x in 130 110 90 70; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .4; shot 6-narrowest
xdotool mousemove 400 300; sleep .4; shot 7-left
