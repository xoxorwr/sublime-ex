#!/bin/bash
# The Problems tab: a build that fails, going through its problems, fixing them, and a terminal, which must not change the list.
# Needs FOLDER with a copy of test/broken.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
t() { xdotool type "$1"; sleep .3; }
k() { xdotool key "$@"; sleep .5; }
xdotool mousemove 149 300 mousedown 1; for x in 180 240 280; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 133 44; xdotool mousemove 500 300; shot 01-none
k ctrl+p; t a.c; k Return; click 95 44; click 236 103; click 133 44; shot 02-build_failed 1.5
k F8; shot 03-first; k F8; k F8; shot 04-third
k shift+F8; k shift+F8; k shift+F8; shot 05-last_file
xdotool mousemove 120 110; shot 06-tooltip .8
click 20 77; shot 07-folded; click 20 77
click 100 99; k ctrl+d; t "health"; k Up; k Home; k Return; shot 08-edited_above
k F8; k F8; shot 09-moved_with_the_text
k ctrl+a; t 'int main(void) { return 0; }'; k ctrl+p; t b.c; k Return; k ctrl+h; k Escape
click 95 44; click 236 103; click 133 44; shot 10-one_left 1.5
k F8; k ctrl+d; t "health"; click 95 44; click 236 103; click 133 44; shot 11-all_fixed 1.5
click 448 333; sleep .8; t "cc -c -o /dev/null d.c d.d; cc -c -Wall -o /dev/null sub/c.c"; k Return; shot 12-terminal_ignored 1
