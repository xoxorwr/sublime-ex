# sublime-ex

A UI mod for Sublime Text.

## Features

- [Search in the side bar](docs/search.md)
- [Per-view find](docs/find.md)
- [Terminal](docs/terminal.md)
- [Drag to split](docs/splits.md)

## Install

Requires Sublime Text build 4215 (x86-64, X11) in `/opt/sublime_text`, and Zig 0.17 to build.

```sh
make
ln -s "$PWD/plugin" ~/.config/sublime-text/Packages/stmod
```

## Use

Quit Sublime Text, then run `./run.sh`.

Each feature page has its key bindings.
