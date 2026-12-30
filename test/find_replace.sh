#!/bin/bash
# Replacing in a new tab: groups, case, empty matches, whole words, all matches selected, history. Bindings as in find.sh.
shot() { import -window root "$SHOTS-$1.png"; }
key() { xdotool key --delay 60 "$@"; sleep .3; }
type() { xdotool type --delay 40 "$1"; sleep .5; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep ${4:-.3}; }
xdotool mousemove 230 44 click 1; sleep .4; key ctrl+n; xdotool mousemove 400 500; sleep .2
type 'one_two Foo foo FOO food (foo) a.b'; key Return; type 'x héllo 漢字 foo'; key ctrl+Home
key ctrl+h alt+r; type '(\w+)_(\w+)'; key Tab; type '$2-$1'; key Return; shot groups
key Tab ctrl+a; type foo; key alt+r alt+w alt+p Tab ctrl+a; type bar; key ctrl+alt+Return; shot case
key Tab ctrl+a; type 'a.b'; key Return; shot literal_word
key alt+w alt+r ctrl+a; type '^'; key Tab ctrl+a; type '> '; key ctrl+alt+Return; shot empty_matches
key Tab ctrl+a; type '漢'; shot wide
key Up Up; shot history
key ctrl+a; type 'ba'; key alt+Return; type Z; shot all_selected
key Escape Escape; key ctrl+z ctrl+z ctrl+z ctrl+z ctrl+z; shot undone
