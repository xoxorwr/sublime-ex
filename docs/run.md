# Run and debug

Build, run and debug the programs of a project from the side bar.

![Run and debug](screenshot-run.png)

Add them to the project file:

```json
"run":
[
    { "name": "server", "build": "make server", "cmd": "./server --port 4000" },
    { "name": "client", "build": "make client", "cmd": "./client localhost" },
    { "name": "both", "start": ["server", "client"] }
]
```

| | |
|---|---|
| `cmd` | the program to run |
| `build` | runs first |
| `dir` | folder to run in |
| `start` | other targets to start together |
| `debugger` | `lldb-dap` (default), `gdb`, or another [DAP](https://microsoft.github.io/debug-adapter-protocol/) debugger |
| `launch` | settings for the debugger |

Debugging needs LLDB or gdb 14, and a program built with debug information.

Click next to a line number to add a breakpoint.

| Key | |
|---|---|
| F5 | debug, continue or pause |
| F10, F11, Shift+F11 | step over, into, out |
| Ctrl+Shift+F5 | restart |
| Shift+F5 | stop |
