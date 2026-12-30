#!/bin/bash
# Drags in a two-column layout. DROP="x y" or click; START="x y" is the tab;
# DROP2 drags whatever tab is then at START; MULTI="x y" is ctrl+clicked first.
bash "$(dirname "$0")/panes.sh"
START=${START:-60 45}
drag() {
  read -r a b <<<"$START"; read -r x y <<<"$1"
  xdotool mousemove $a $b; sleep .2; xdotool mousedown 1; sleep .2
  if [ "$1" != click ]; then
    for i in $(seq 1 15); do xdotool mousemove $((a + (x - a) * i / 15)) $((b + (y - b) * i / 15)); sleep .03; done
    sleep .3
  fi
  [ -n "${SHOT:-}" ] && import -window root "$SHOT"
  xdotool mouseup 1; sleep 1.2
}
if [ -n "${MULTI:-}" ]; then
  xdotool mousemove $START click 1; sleep .3
  xdotool keydown ctrl mousemove $MULTI click 1 keyup ctrl; sleep .4
fi
drag "$DROP"
[ -n "${DROP2:-}" ] && drag "$DROP2"
import -window root "$SHOT_AFTER"
