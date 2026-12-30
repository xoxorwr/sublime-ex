#!/bin/sh
# Starts Sublime Text with the mod. Quit any running instance first.
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec env LD_PRELOAD="$here/build/stmod.so" /opt/sublime_text/sublime_text "$@"
