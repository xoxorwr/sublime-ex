# sublime-ex

A UI mod for Sublime Text.

## Features

- Search and replace in the side bar, with results as a tree or a list
- Drag a tab to the edge of a pane to split it, with a live preview

## Install

Requires Sublime Text build 4215 (x86-64, X11) in `/opt/sublime_text`.

```sh
make
ln -s "$PWD/plugin" ~/.config/sublime-text/Packages/stmod
```

## Use

Quit Sublime Text, then run `./run.sh`.

To open search with a key:

```json
{ "keys": ["ctrl+shift+f"], "command": "stmod_search" }
```
