#!/bin/sh
# Starts Sublime Text with the mod from this folder, on this folder. Quit any running instance first.
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec env LD_PRELOAD="$here/build/stmod.so" "${SUBLIME_DIR:-/opt/sublime_text}/sublime_text" "$here" "$@"
