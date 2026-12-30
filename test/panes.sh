#!/bin/bash
# Two-column layout via the default key binding.
xdotool mousemove 300 300 click 1; sleep .3
xdotool key alt+shift+2; sleep 1
[ -n "${SHOT_PANES:-}" ] && import -window root "${SHOT_PANES:-/dev/null}"
