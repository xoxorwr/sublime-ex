#!/bin/bash
# Each view has its own find box: tabs, splits, a narrow view, the side bar's search, the terminal, closing tabs.
shot() { import -window root "$SHOTS-$1.png"; }
key() { xdotool key --delay 60 "$@"; sleep .3; }
type() { xdotool type --delay 40 "$1"; sleep .5; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 230 44 click 1; sleep .4; key ctrl+Home ctrl+f; type panel
click 430 44; key ctrl+f; type build; shot second
click 230 44; shot first
key ctrl+f; key alt+shift+2; sleep .5; shot split
key ctrl+shift+2; sleep .4; shot moved
click 600 300; key ctrl+f; type return; shot narrow
click 260 300; key ctrl+f; key ctrl+shift+p; sleep .3; type wrap; shot palette
key Escape; type x; shot after_palette
click 57 44; type needle; shot side_search
key alt+grave; sleep .8; type 'echo hi'; shot terminal
click 260 200; key ctrl+f; type y; shot back
key ctrl+w; sleep .6; shot closed
