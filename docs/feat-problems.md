# Problems

Errors and warnings, in the side bar and in the editor.

![Problems](screenshot-problems.png)

They come from [language servers](feat-lsp.md) and from builds: before a program of the [Run tab](feat-run.md), and with Ctrl+B if the build system has `"target": "stmod_build"`.
C, C++, D, Go, Odin, Rust and Zig work, and others that print them the same way.

Click one to go to it and see all of its message. Building again replaces what that build found before.

| Key | |
|---|---|
| F8 | next problem |
| Shift+F8 | previous problem |
