#!/bin/bash
# Tabs: new, switch, close, and exit in the last one, which closes the panel. Then two windows.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2
xdotool mousemove 319 333 click 1; sleep 1.2; xdotool type "echo second; sleep 50"; xdotool key Return; shot 1-two
xdotool key ctrl+Page_Up; sleep .3; xdotool type "echo first"; xdotool key Return; shot 2-first
xdotool mousemove 440 333 click 1; shot 3-second-closed
xdotool key alt+shift+F12; shot 4-hidden
xdotool key alt+shift+F12; shot 5-shown-again
xdotool type "exit"; xdotool key Return; shot 6-exited 1
xdotool type "/**/"; shot 7-editor-has-keys
xdotool key alt+grave; sleep 1; xdotool type "sleep 77"; xdotool key Return; sleep .5
xdotool key ctrl+shift+n; sleep 1.5; xdotool key ctrl+shift+w; shot 8-window-closed 1
