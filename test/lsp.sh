#!/bin/bash
# A language server (clangd): completion, parameters, references, renaming, going to a definition. Needs FOLDER with a copy of test/game.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
key() { xdotool key "$@"; sleep .35; }
type() { xdotool type --delay 50 "$1"; sleep .2; }
open() { key ctrl+p; type "$1"; sleep .5; key Return; }
line() { key ctrl+g; type "$1"; sleep .2; key Return; }
palette() { key ctrl+shift+p; type "$1"; sleep .4; key Return; }
xdotool mousemove 149 300 mousedown 1; for x in 180 240 300 340; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1
open client.c; sleep 4; key ctrl+r; shot 1-symbols 1; key Escape
open server.c; sleep 2; key ctrl+f; key Escape; key ctrl+End; type "int more(void) { pri"; shot 2-list 1.8
key Return; shot 3-parameters 1.2; key Escape; key Escape; key ctrl+shift+Home; xdotool key ctrl+End; for i in 1 2 3 4 5 6; do xdotool key ctrl+z; done; sleep .3
line 35:23; key F12; shot 4-definition 1
open server.c; line 35:23; key shift+F12; shot 5-quick 1.2; key Escape; palette "Find All References"; shot 5-references 1.2
open server.c; line 35:23; palette "Rename Symbol"; sleep 1; type renamed; shot 6-rename; key Return; shot 7-renamed 1.5
