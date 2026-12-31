#!/bin/bash
# The Run tab with the mouse: a click in the gutter, two programs, switching, variables, a frame. Needs FOLDER with server.c and client.c.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
go() { xdotool key ctrl+p; sleep .4; xdotool type "$1"; sleep .4; xdotool key Return; sleep .8; }
xdotool mousemove 149 300 mousedown 1; sleep .1
for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 150 44
go "client.c"; click 365 146; shot 1-gutter       # line 5
go "server.c"; click 365 260; shot 2-gutter       # line 11: every fourth hit
click 320 143; shot 3-both 4.5                    # debug "both"
click 40 163; shot 4-first
click 14 296; shot 5-opened 1
xdotool mousemove 40 188; shot 6-tip 1.2
go "client.c"; shot 7-other
