#!/bin/bash
# The Settings tab: open it, search, change values with the mouse and the keys, set back, open a file.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.5}"; import -window root "$s/$1.png"; }
key() { xdotool key "$@"; sleep .3; }
type() { xdotool type --delay 50 "$1"; sleep .2; }
palette() { key ctrl+shift+p; type "$1"; sleep .4; key Return; }
clear_() { key ctrl+a; key BackSpace; }
user=$(ls -d "$s"/../*/config/sublime-text/Packages/User | head -1)
keep() { cp "$user/$1.sublime-settings" "$s/$2.txt" 2>/dev/null || echo "no file" > "$s/$2.txt"; }
xdotool mousemove 149 300 mousedown 1; for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1
palette "Side Bar: Settings"; shot 1-tab 1.5; keep Preferences 1
type "line num"; shot 2-search; key Down; shot 3-chosen; key space; shot 4-off 1; keep Preferences 4
key space; key space; key space; sleep .8; keep Preferences 5
key Tab; clear_; type "font_size"; key Down; key Down; key Return; key ctrl+a; type "14"; key Return; shot 6-size 1.2; keep Preferences 6
key Delete; shot 7-back 1.2; keep Preferences 7
key Tab; clear_; type "caret style"; key Down; key Return; shot 8-list; key Up; key Return; shot 9-list-done 1; keep Preferences 9
