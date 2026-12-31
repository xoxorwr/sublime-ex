#!/bin/bash
# FOLDER=/usr/include: overlapping searches, the match limit, clicks while results arrive.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
click() { xdotool mousemove $1 $2; sleep .1; xdotool click ${3:-1}; sleep ${4:-.1}; }
click 57 44
for w in define int struct e return; do
  xdotool key ctrl+a; xdotool type --delay 90 $w
  for y in 180 220 260 300; do click 20 $y; done
  click 60 106
done
xdotool key ctrl+a; xdotool type --delay 140 define; sleep 2; shot 1limit
xdotool key ctrl+a; xdotool type --delay 30 zlibVersion; sleep 2.5; shot 2narrow
