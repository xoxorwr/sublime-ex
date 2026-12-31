#!/bin/bash
# One key goes to the terminal and back to the file, leaving it open; another shows or hides it, from either. Needs FOLDER with a.txt.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep .4; import -window root "$s/$1.png"; }
t() { xdotool type "$1"; sleep .3; }
k() { xdotool key "$@"; sleep .6; }
palette() { k ctrl+shift+p; t "$1"; k Return; sleep .3; }
k ctrl+p; t a.txt; k Return; t "1file "
k alt+grave; sleep .8; t "echo 2term >> t.txt"; k Return; shot 1-terminal
k alt+grave; t "3file "; shot 2-file
k alt+grave; t "echo 4term >> t.txt"; k Return; shot 3-terminal
k alt+shift+F12; t "5file "; shot 4-hidden
k alt+shift+F12; t "echo 6term >> t.txt"; k Return; shot 5-shown
k alt+grave; k alt+shift+F12; t "7file "; shot 6-hidden_from_file
k alt+grave; t "echo 8term >> t.txt"; k Return; shot 7-shown_by_switching
palette "Terminal: Hide"; t "9file "; shot 8-hidden_by_palette
palette "Terminal: Show"; t "echo 10term >> t.txt"; k Return; shot 9-shown_by_palette
