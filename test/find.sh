#!/bin/bash
# The find box over a view, in src/main.c. Needs ctrl+f and ctrl+h bound to stmod_find, see docs/journey.md.
shot() { [ -z "${SHOTS:-}" ] || import -window root "$SHOTS-$1.png"; }
key() { xdotool key --delay 60 "$@"; sleep .3; }
type() { xdotool type --delay 40 "$1"; sleep .5; }
xdotool mousemove 230 44 click 1; sleep .2; xdotool mousemove 400 450; sleep .3
key ctrl+Home ctrl+f; shot open
type static; shot typed
key Return Return; shot next
key shift+Return; shot previous
key alt+w; shot word
key alt+w alt+r ctrl+a; type '(\w+)_event\('; shot regex
key ctrl+a; type '(foo'; shot invalid
key ctrl+a; type 'int '; key ctrl+h; shot replace
type 'long '; key Return; shot one
key ctrl+alt+Return; shot all
key Escape; shot closed
key ctrl+z; shot undone
key ctrl+f; for _ in $(seq 6); do xdotool click 5; done; sleep .3; shot scrolled
