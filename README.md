# sublime-ex

A UI mod for Sublime Text.

## Features

- Search and replace in the side bar
  <img width="1032" height="679" alt="screenshot-search" src="https://github.com/user-attachments/assets/daa6f9cc-8515-4a7c-9630-db0ea6435779" />

- Terminal with tabs
  <img width="1032" height="679" alt="screenshot-term" src="https://github.com/user-attachments/assets/473519e0-8433-44bc-8062-39e1620587c5" />

- Drag and drop tabs to split the editor with the mouse

https://github.com/user-attachments/assets/22ec9939-5ce5-429f-b074-c96f51b3826c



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
