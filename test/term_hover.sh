#!/bin/bash
# Holding ctrl underlines the link under the mouse, also while the editor has the keys. Needs the FOLDER of term_seek.sh.
s=${SHOTS:?}; mkdir -p "$s"
shot() { sleep "${2:-.4}"; import -window root "$s/$1.png"; }
xdotool mousemove 500 200 click 1; sleep .4; xdotool key alt+grave; sleep 1.2
xdotool type "clear; echo '[INFO] [ app.d:94 ] pack: 366 entries'; echo localhost:4000; echo see https://sublimetext.com/docs.; printf '\\e]8;;https://x.org\\e\\\\made by a program\\e]8;;\\e\\\\ no\\n'"; xdotool key Return; sleep .6
xdotool mousemove 290 360; sleep .2; xdotool mousemove 291 361; shot 1-no_ctrl
xdotool keydown ctrl; shot 2-ctrl
for i in $(seq 12); do xdotool mousemove $((236 + i * 4)) $((359 + i % 5)); sleep .06; import -window root -crop 640x20+150+355 +repage "$s/move-$i.png"; done
echo "different pictures while moving: $(for i in $(seq 12); do magick "$s/move-$i.png" rgb:- | md5sum; done | sort -u | wc -l)" > "$s/moves"
xdotool mousemove 200 380; shot 3-not_a_link
xdotool mousemove 260 400; shot 4-address
xdotool mousemove 200 419; shot 5-made
xdotool keyup ctrl; shot 6-released
xdotool mousemove 450 200 click 1; sleep .2; xdotool mousemove 291 361; sleep .2; xdotool keydown ctrl; shot 7-editor_has_keys
xdotool mousemove 450 200; shot 8-left; xdotool keyup ctrl
