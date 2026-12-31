#!/bin/bash
# Problems of several builds: each replaces only its own. Needs FOLDER with a copy of test/broken.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
click() { xdotool mousemove $1 $2; sleep .15; xdotool click ${3:-1}; sleep .3; }
k() { xdotool key "$@"; sleep .5; }
build() { click 95 44; click 212 $1; } # the hammer of a target: 103, 125, 147
show() { sleep "$2"; click 133 44; shot "$1"; }
xdotool mousemove 149 300 mousedown 1; for x in 180 240 280; do xdotool mousemove $x 300; sleep .05; done; xdotool mouseup 1; sleep .3
click 95 44; shot 1-targets
build 103; click 212 125; show 2-both 1.6          # b.c is in both, listed once
sed -i 's/missing/0/' $FOLDER/sub/c.c
build 125; show 3-c_fixed_a_stays 1.6              # b.c is found again
sed -i 's/helth/health/' $FOLDER/b.c
build 125; show 4-shared_fixed 1.6                 # gone, though the first was not built again
build 147; sleep .2; click 212 103; show 5-slow_goes_on .8 # the first again while the slow one builds: nothing twice
printf 'int main(void) { return 0; }\n' > $FOLDER/a.c
build 147; sleep .2; click 212 103; show 6-a_fixed_meanwhile .8
show 7-slow_done 2
