#!/bin/bash
# Switches theme and color scheme with the find box and a terminal open, then with the side bar hidden.
# Bindings as in find.sh, alt+` for stmod_terminal. Needs CONFIG, the folder of the user's settings.
shot() { import -window root "$SHOTS-$1.png"; }
key() { xdotool key --delay 60 "$@"; sleep .3; }
use() { printf '{"hardware_acceleration": "none", "update_check": false, "theme": "%s", "color_scheme": "%s"}' "$1" "$2" > "$CONFIG/Preferences.sublime-settings"; sleep 1.8; }
xdotool mousemove 230 44 click 1; sleep .2; xdotool mousemove 400 250; key ctrl+Home alt+grave; sleep .7; xdotool type 'seq 40'; xdotool key Return
xdotool mousemove 230 200 click 1; key ctrl+Home ctrl+f; xdotool type --delay 40 static; sleep .5; shot 1before
use "Default Dark.sublime-theme" "Mariana.sublime-color-scheme"; shot 2dark
use "Adaptive.sublime-theme" "Breakers.sublime-color-scheme"; shot 3light
key ctrl+k ctrl+b; use "Default Dark.sublime-theme" "Monokai.sublime-color-scheme"; shot 4hidden
key ctrl+k ctrl+b; shot 5shown
