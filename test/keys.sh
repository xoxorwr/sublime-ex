#!/bin/bash
# Who has the keys: the file's cursor stops while the terminal, a side bar field or the palette has them, and typing goes
# to the right place after each change. Needs FOLDER with a.txt of 30 lines; the terminals write what they got to t.txt.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
t() { xdotool type "$1"; sleep .3; }
k() { xdotool key "$@"; sleep .5; }
palette() { k ctrl+shift+p; t "$1"; k Return; sleep .5; }
k ctrl+p; t a.txt; k Return; sleep .4; t "1file "
k alt+grave; sleep .8; t "echo 2term >> t.txt"; k Return; shot 1a-terminal; shot 1b-terminal .35; shot 1c-terminal .35
k ctrl+shift+p; t "bookm"; shot 2-palette; k Escape; t "3file "; shot 3-file
xdotool mousemove 400 480 click 1; sleep .4; t "echo 4term >> t.txt"; k Return
palette "Search in Proj"; t "line 2"; k Return; sleep .8; shot 4a-search; shot 4b-search .35
k Down; k Down; k space; k Down; shot 5-results .8
k Escape; t "5file "; shot 6-file
xdotool mousemove 400 480 click 1; sleep .4; palette "Find in View"; t "line 7"; shot 7-find_box; k Escape
xdotool mousemove 400 480 click 1; sleep .4; t "exit"; k Return; sleep .6; t "6file "; shot 8-shell_ended
