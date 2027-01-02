# Run and debug

Build, run and debug the programs of a project from the side bar.

![Run and debug](screenshot-run.png)

In the project file, `build_systems` are Sublime's own, and `run` lists the programs. The + in the Run tab adds an example.

```json
"build_systems":
[
    { "name": "server", "target": "stmod_build", "shell_cmd": "make server" },
    { "name": "client", "target": "stmod_build", "shell_cmd": "make client" }
],
"run":
[
    { "name": "server", "build": "server", "cmd": "./server --port 4000" },
    { "name": "client", "build": "client", "cmd": "./client localhost" },
    { "name": "both", "start": ["server", "client"] }
]
```

| | |
|---|---|
| `cmd` | the program to run |
| `build` | name of the build system to run first |
| `working_dir` | folder to run in |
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

After a step, what it changed is marked with the old and the new value.

The hammer of a program builds without starting it. Ctrl+B and Ctrl+Shift+B build as always in Sublime, which needs the project to be open (Project > Open Project).
With `"target": "stmod_build"` that runs in the terminal, and errors show in [Problems](feat-problems.md).
