# Terminal

Terminals with tabs, in a panel below the editor. Drag a tab to split the panel, or
into the editor and back.

Powered by [Ghostty](https://ghostty.org)'s terminal engine, `libghostty-vt`.

![Terminal](screenshot-term.png)

```json
{ "keys": ["alt+f12"], "command": "stmod_terminal" },
{ "keys": ["alt+shift+f12"], "command": "stmod_terminal", "args": { "hide": true } }
```

The first goes to the terminal and back to the file, the second shows or hides the panel.
Use `"new": true` to open another terminal.

| Key | |
|---|---|
| Ctrl+Shift+C, Ctrl+Shift+V | copy, paste |
| Ctrl+PageUp, Ctrl+PageDown | switch tabs |
| Ctrl+click | open a path or link |
