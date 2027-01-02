# sublime-ex

Native UI mod for Sublime Text: debugger, terminal, LSP, side bar search, drag & drop splits.

https://github.com/user-attachments/assets/b2e1a23f-8af1-465e-b34d-3e042566928c

## Features

**Side bar tabs**

- [Search](docs/feat-search.md): search and replace in the project
- [Run](docs/feat-run.md): build, run and debug
- [Problems](docs/feat-problems.md): errors and warnings
- [Settings](docs/feat-settings.md): all settings, packages included

**Editor**

- [Language servers](docs/feat-lsp.md): completion, hover, definitions, rename
- [Find](docs/feat-find.md): find and replace per view
- [Sticky scroll](docs/feat-sticky.md): the block you are in stays in view
- [Splits](docs/feat-splits.md): drag tabs to split

**Panel**

- [Terminal](docs/feat-terminal.md): tabs and splits

## Install

Requires Sublime Text build 4215 on Linux (x86-64, X11). Building needs git, Python 3 and Zig 0.17.

```sh
make
sudo make install
```

If Sublime Text is not in `/opt/sublime_text`, add `SUBLIME_DIR=/its/folder` to `make install`.

## Use

Quit Sublime Text, then open **Sublime Text (sublime-ex)** from your applications menu, or run `sublime-ex` in a terminal.
The usual Sublime Text entry still starts it without the mod.

## Packaging

```sh
make
make install DESTDIR="$pkgdir" PREFIX=/usr
```

Needs Sublime Text, exactly build 4215: the mod turns itself off with any other. Building
needs a C compiler, make, git, Python 3 and Zig 0.17.

| Variable | Default |
|---|---|
| `PREFIX` | `/usr/local` |
| `LIBDIR` | `$PREFIX/lib` |
| `SUBLIME_DIR` | `/opt/sublime_text` |

To build without network, get Ghostty at the commit in `tools/ghostty.sh`, run
`zig build --fetch=needed -Demit-lib-vt=true` in it, then build with
`GHOSTTY_SRC=/path/to/ghostty make`.
