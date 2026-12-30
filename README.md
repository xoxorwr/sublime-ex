# sublime-ex

A UI mod for Sublime Text.

| | |
|:---:|:---:|
| https://github.com/user-attachments/assets/4bf14e53-e215-4182-9e9f-4927fbdbf95f | ![aa](docs/screenshot-term.png) |

## Features

- Search and replace in the side bar, with results as a tree or a list
- Terminal with tabs, in a panel below the editor; drag tabs to split it, or into the editor and back
- Drag a tab to the edge of a pane to split it, with a live preview

## Install

Requires Sublime Text build 4215 (x86-64, X11) in `/opt/sublime_text`, and Zig 0.17 to build.

```sh
make
ln -s "$PWD/plugin" ~/.config/sublime-text/Packages/stmod
```

## Use

Quit Sublime Text, then run `./run.sh`.

Key bindings:

```json
{ "keys": ["ctrl+shift+f"], "command": "stmod_search" },
{ "keys": ["alt+f12"], "command": "stmod_terminal" }
```

In the terminal, Ctrl+Shift+C and Ctrl+Shift+V copy and paste, Ctrl+PageUp and
Ctrl+PageDown switch tabs, and Ctrl+click opens a path or link.
