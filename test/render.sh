#!/bin/bash
# Usage: test/render.sh none|opengl OUTDIR [INPUT_SCRIPT]
# Runs Sublime in Xephyr with a throwaway config and takes a screenshot.
set -u
mode=$1; out=$(realpath "$2")/$1; root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$out/config/sublime-text/Packages/User" "$out/cache"
ln -sfn "$root/plugin" "$out/config/sublime-text/Packages/stmod"
echo "{\"hardware_acceleration\": \"$mode\", \"update_check\": false${THEME:+, \"theme\": \"$THEME\"}}" \
  > "$out/config/sublime-text/Packages/User/Preferences.sublime-settings"
state() { xprop -root _NET_CURRENT_DESKTOP _NET_ACTIVE_WINDOW; }
before=$(state)
if [ -n "${MY_THEME:-}" ]; then  # copies of the user's theme and scheme, read only
  u=$HOME/.config/sublime-text/Packages/User
  cp "$u/Adaptive.sublime-theme" "$u/focus-v3.sublime-color-scheme" "$out/config/sublime-text/Packages/User/"
  echo "{\"hardware_acceleration\": \"$mode\", \"update_check\": false, \"theme\": \"Adaptive.sublime-theme\", \"color_scheme\": \"focus-v3.sublime-color-scheme\"}" \
    > "$out/config/sublime-text/Packages/User/Preferences.sublime-settings"
fi
[ -z "${OPEN_FILES:-}" ] || cp "$root/test/setup_open_files.py" "$out/config/sublime-text/Packages/User/"
make -s -C "$root" build/testwin || exit 1
exec 4< <(exec "$root/build/testwin")
wpid=$!
trap 'kill $wpid 2>/dev/null' EXIT
read -r -t 5 win <&4 || { echo "no host window"; exit 1; }
sleep 1
desk=$(xprop -id "$win" _NET_WM_DESKTOP | grep -o '[0-9]*$')
if [ "$desk" != 1 ] || [ "$(state)" != "$before" ]; then
  echo "host window is not isolated on workspace 2 (desktop=$desk), stopping"; exit 1
fi
echo "host window on workspace 2, focus unchanged"
exec 3< <(exec Xephyr -parent "$win" -no-host-grab -displayfd 1 -screen 1000x700 -nolisten tcp 2>"$out/xephyr.log")
xpid=$!
read -r -t 10 num <&3 || { echo "Xephyr failed"; cat "$out/xephyr.log"; kill $xpid; exit 1; }
DISPLAY=:$num GDK_BACKEND=x11 XDG_CONFIG_HOME=$out/config XDG_CACHE_HOME=$out/cache \
  STMOD_TEST=1 LD_PRELOAD=${HOOK:-$root/build/stmod.so} \
  FOLDER="${FOLDER:-}" setsid "${SUBLIME_DIR:-/opt/sublime_text}/sublime_text" --multiinstance -w -n "$root/src/main.c" "$root/Makefile" ${FOLDER:+"$FOLDER"} ${FOLDER2:+"$FOLDER2"} >"$out/log" 2>&1 &
spid=$!
for _ in $(seq 60); do grep -q renderer= "$out/log" 2>/dev/null && break; sleep .2; done
sleep 1.5
if [ -n "${3:-}" ]; then DISPLAY=:$num FOLDER="${FOLDER:-}" bash "$3"; fi  # input script, nested display only
DISPLAY=:$num import -window root "$out/shot.png"
kill -0 $spid 2>/dev/null || echo "[stmod] no instance survived"
# Closing our own X server ends only the instance connected to it.
kill $xpid; sleep 1
# One that hangs does not notice. The group is also its plugin host.
if kill -0 $spid 2>/dev/null; then echo "[stmod] it hung, killed"; kill -KILL -- -$spid; fi
echo "== $mode"; cat "$out/log"
