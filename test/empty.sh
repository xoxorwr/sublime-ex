#!/bin/bash
# A pane whose only tab is dragged away must close. HOW=bar (other tab bar), out (own window), body, stay (dropped back).
# bar3: three panes, the middle one empties and the tabs of the last must survive.
drag() {
  xdotool mousemove $1 $2; sleep .2; xdotool mousedown 1; sleep .2
  for i in $(seq 1 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .03; done
  sleep .3; xdotool mouseup 1; sleep 1.2
}
drag 60 45 780 300                      # first tab to a new right pane
import -window root "$SHOTS-1.png"
case $HOW in
  bar) drag 460 45 250 45;;  back) drag 60 45 600 45;;
  bar3) drag 460 45 200 540; xdotool mousemove 300 200 click 1; xdotool key ctrl+n; sleep .5; drag 300 45 780 200
    import -window root "$SHOTS-1.png"; drag 60 $((27 + 276 + 18)) 250 45;;
  out) drag 460 45 900 650;; body) drag 460 45 200 300;; stay) drag 460 45 520 50;;
  # Presses on buttons are no tab drags: nothing may close, move or split.
  close) xdotool mousemove 300 300 click 1; drag 196 45 200 540;;
  plus) drag 217 45 200 540;;
esac
import -window root "$SHOTS-2.png"
