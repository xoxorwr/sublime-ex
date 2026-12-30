#!/bin/bash
# Needs FOLDER with "needle" in it. Open files only, ignored files, opening results in an editor.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 80 44; xdotool type --delay 30 include; sleep .8
click 319 107; click 316 131 1 .9; shot 1openonly    # only main.c and Makefile
click 316 131 1 .5; click 60 82; xdotool key ctrl+a; xdotool type --delay 30 needle; sleep .8
click 316 182 1 .9; shot 2ignored                   # also ignored.log
click ${LINK:-190} 214 1 1.2; shot 3editor
