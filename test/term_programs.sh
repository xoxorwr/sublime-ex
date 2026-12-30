#!/bin/bash
# Full screen programs, the wheel, and the mouse in tmux.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.6}"; import -window root "$s/$1.png"; }
run() { xdotool type "$1"; xdotool key Return; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2
run "less ../Makefile"; sleep .6; xdotool mousemove 400 450 click 5 click 5; shot 1-less
xdotool key q; sleep .3; run "vim -u NONE -N ${s}/v.txt"; sleep .8; xdotool type "ihello wörld"; xdotool key Escape Up alt+x; shot 2-vim
xdotool type ":wq"; xdotool key Return; sleep .4
run "seq 1 500"; sleep .5; xdotool click 4 click 4 click 4; shot 3-scrolled
xdotool key shift+End; run "tmux -L stmodtest -f /dev/null new 'tmux -L stmodtest set -g mouse on; tmux -L stmodtest split-window -h; exec bash'"; sleep 1.2
xdotool mousemove 250 430 click 1; sleep .3; run "echo left"; shot 4-tmux 1
tmux -L stmodtest kill-server; sleep .5
run "sleep 30"; sleep .3; xdotool key ctrl+c; sleep .2; run "printf '\\e[?2026hHELD'; sleep 1; printf '\\e[?2026l'"; shot 5-after 1.5
