# Run and debug

Build, run and debug the programs of a project, several at once, from the Run tab of the side bar.

![Run and debug](screenshot-run.png)

Add them to the project file; the button next to "Targets" opens it:

```json
"run":
[
    { "name": "server", "build": "make server", "cmd": "./server --port 4000" },
    { "name": "client", "build": "make client", "cmd": "./client localhost" },
    { "name": "both", "start": ["server", "client"] }
]
```

Only `name` and `cmd` are needed. Changed files are saved before a program starts, unless `save_all_on_build` is off.

If you opened a folder without a project, the project file in that folder is used.

| | |
|---|---|
| `build` | runs first; leave it out to debug what is already built |
| `dir` | folder to run in, also for `cmd`; else that of the project file |
| `start` | starts these targets instead |
| `debugger` | `lldb-dap` by default; `gdb`, or the command of another that speaks the [Debug Adapter Protocol](https://microsoft.github.io/debug-adapter-protocol/) |
| `launch` | more settings for that debugger |

If strings or arrays look odd, give lldb a formatter for your language:

```json
"launch": { "initCommands": ["command script import /path/to/formatter.py"] }
```

| | |
|---|---|
| Zig | `lib/lldb/pretty_printers.py` in the folder of Zig 0.17; build with `-fllvm` |
| Rust | `lib/rustlib/etc/lldb_lookup.py` in the folder that `rustc --print sysroot` prints, and `"command source /path/to/lldb_commands"` if that is next to it |
| Odin | `base/runtime/odin_debugger.py` in the folder of Odin |
| D | `lldb_dlang.py` from [dlang-debug](https://github.com/Pure-D/dlang-debug) |
| Go | has one for gdb: `"debugger": "gdb -x /path/to/go/src/runtime/runtime-gdb.py"` |

Debugging needs `lldb-dap` (part of LLDB) or gdb 14. Build with debug information, `-g` for most compilers.
Use gdb for Zig, unless you build with `-fllvm`: else LLDB does not know it. With gdb, a program cannot read from the terminal.

The triangle of a target runs it, the bug debugs it; only then do breakpoints stop it.

Click next to a line number to add a breakpoint. The pencil on it in the side bar sets a condition.
While a program is paused, point at a variable to see its value.

| Key | |
|---|---|
| F5 | start the last target again; continue, or pause |
| F10, F11, Shift+F11 | step over, into, out |
| Ctrl+Shift+F5 | restart |
| Shift+F5 | stop |
