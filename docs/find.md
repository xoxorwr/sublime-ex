# Per-view find

Find and replace in a corner of the view. Each view keeps its own search.

<img width="934" height="317" alt="image" src="https://github.com/user-attachments/assets/b1e5f078-8e08-416c-bf92-6fbd723e8c98" />


```json
{ "keys": ["ctrl+f"], "command": "stmod_find" },
{ "keys": ["ctrl+h"], "command": "stmod_find", "args": { "replace": true } }
```ghostty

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
