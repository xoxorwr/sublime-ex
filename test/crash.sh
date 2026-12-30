#!/bin/bash
# Two columns; tab(s) moved to the right pane, then the right tab dropped on the left pane's bottom.
drag() {
  xdotool mousemove $1 $2; sleep .2; xdotool mousedown 1; sleep .2
  for i in $(seq 1 15); do xdotool mousemove $(($1 + ($3 - $1) * i / 15)) $(($2 + ($4 - $2) * i / 15)); sleep .03; done
  sleep .3; xdotool mouseup 1; sleep 1.2
}
bash "$(dirname "$0")/panes.sh"
drag 60 45 600 300                      # first tab to the right pane
[ -n "${KEEP:-}" ] && { xdotool mousemove 600 300 click 1; xdotool key ctrl+n; sleep .6; }
drag 460 45 200 540                     # right tab to the bottom of the left pane
import -window root "$SHOT_AFTER"
xdotool search --class sublime_text >/dev/null && echo "[stmod] ALIVE" || echo "[stmod] CRASHED"
