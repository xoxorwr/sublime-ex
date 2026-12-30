# Per-view find

Find and replace in a corner of the view. Each view keeps its own search.

```json
{ "keys": ["ctrl+f"], "command": "stmod_find" },
{ "keys": ["ctrl+h"], "command": "stmod_find", "args": { "replace": true } }
```

| Key | |
|---|---|
| Enter, Shift+Enter | next, previous match (also F3, Shift+F3) |
| Alt+Enter | select all matches |
| Ctrl+Alt+Enter | replace all |
| Alt+C, Alt+W, Alt+R | match case, whole word, regular expression |
| Alt+L | find in selection |
| Alt+P | preserve case |
| Up, Down | earlier searches |
| Escape | close |
