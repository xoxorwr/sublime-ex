#!/bin/bash
# More splits: nested, moving into another group, reordering, a shell that ends while dragged, closing the window.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.5}"; import -window root "$s/$1.png"; }
slide() { for i in $(seq 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .02; done; }
drag() { xdotool mousemove "$1" "$2"; sleep .15; xdotool mousedown 1; slide "$@"; sleep .2; xdotool mouseup 1; sleep .7; }
run() { xdotool type "$1"; xdotool key Return; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.4
run "exec -a one sleep 81"; for i in "319 two 82" "470 three 83"; do set -- $i; xdotool mousemove $1 333 click 1; sleep 1; run "exec -a $2 sleep $3"; done; sleep .3
drag 210 333 360 333; shot 1-reordered
drag 500 333 770 460; drag 360 333 700 560; shot 2-nested
drag 650 451 650 400; shot 3-line-between-stacked
drag 530 333 300 450; shot 4-moved-into-the-middle
xdotool key ctrl+Prior; shot 5-other-tab
xdotool mousemove 210 333; sleep .1; xdotool mousedown 1; slide 210 333 700 500; pkill -fx "two 82"; sleep .8; xdotool mouseup 1; shot 6-ended-while-dragged
xdotool mousemove 500 100 click 1; sleep .3; xdotool mousemove 644 333 click 1; sleep 1; run "echo alive"; shot 7-new-one-on-the-right
 run "exec -a four sleep 84"; drag 720 333 500 460; shot 8-three-columns
pgrep -fxc "four 84" > "$s/before"; xdotool mousemove 500 100 click 1; xdotool key ctrl+shift+w; sleep 1.5; pgrep -fxc "(one|three|four) 8[134]" > "$s/after"; shot 9
