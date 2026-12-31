#!/bin/bash
# The keys in two windows: the terminal has them in one, the search box in the other, first while its side bar is hidden. Then that one is closed. Needs FOLDER with a.txt of 30 lines.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
t() { xdotool type "$1"; sleep .3; }
k() { xdotool key "$@"; sleep .5; }
palette() { k ctrl+shift+p; t "$1"; k Return; sleep .5; }
front() { xdotool windowraise $1; xdotool windowfocus $1; sleep .6; }
A=$(xdotool search --onlyvisible --name 'Sublime Text' | head -1)
k ctrl+p; t a.txt; k Return; k alt+grave; sleep .8; t "echo A1 >> t.txt"; k Return
k ctrl+shift+n; sleep 1.2; B=$(xdotool search --onlyvisible --name 'Sublime Text' | grep -vx $A | head -1)
xdotool windowmove $B 200 100; front $B; t "B1file "; shot 1-b_file
palette "Search in Proj"; t "B2file "; shot 2-b_no_side_bar
palette "Open Files in Side"; palette "Search in Proj"; t "B2field"; shot 2-b_field
front $A; t "echo A2 >> t.txt"; k Return; shot 3-a_terminal
xdotool mousemove 500 150 click 1; sleep .3; t "A3file "; shot 4-a_file
front $B; t "B3file "; shot 5-b_file_again
palette "Search in Proj"; k ctrl+shift+w; sleep .5; xdotool key Tab; shot 6-b_closing .6
