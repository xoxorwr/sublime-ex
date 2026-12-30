#!/bin/bash
# A lot of output, and ctrl+c while it runs.
s=${SHOTS:?}; mkdir -p "$s"
run() { xdotool type "$1"; xdotool key Return; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2
run "bash -c 'time seq 1 5000000' 2> ${s}/time"; for _ in $(seq 60); do grep -q real "$s/time" 2>/dev/null && break; sleep .25; done
run "yes 'the quick brown fox ★ 漢字'"; sleep 3
p=$(pgrep -nf "^/opt/sublime_text/sublime_text.*/src/main.c"); a=$(awk '{print $14+$15}' /proc/$p/stat); sleep 2; b=$(awk '{print $14+$15}' /proc/$p/stat)
echo "cpu while flooding: $(( (b - a) / 2 ))%"; grep VmRSS /proc/$p/status
xdotool key ctrl+c; sleep .5; run "echo stopped > ${s}/stopped"; sleep .7; cat "$s/stopped" "$s/time"
import -window root "$s/end.png"
