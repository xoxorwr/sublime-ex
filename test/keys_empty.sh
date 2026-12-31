#!/bin/bash
# The same as keys.sh in a window without files, then with a new one.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
t() { xdotool type "$1"; sleep .3; }
k() { xdotool key "$@"; sleep .5; }
palette() { k ctrl+shift+p; t "$1"; k Return; sleep .5; }
k ctrl+w; k ctrl+w; k alt+grave; sleep .8; t "echo 7term >> t.txt"; k Return; shot 9-no_files
palette "Search in Proj"; t "8field"; shot 10-search_no_files
k ctrl+n; t "9new"; shot 11-new_file
palette "Search in Proj"; xdotool key ctrl+k ctrl+b; sleep 1; t "10file"; shot 12-side_bar_hidden
