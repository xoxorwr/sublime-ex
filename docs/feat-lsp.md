# Language servers

Completion, errors and Goto Definition from the [language server](https://microsoft.github.io/language-server-protocol/) of your language.

These work once the server is installed:

| Language | Server |
|---|---|
| C, C++ | clangd |
| D | dls |
| Go | gopls |
| Odin | ols |
| Rust | rust-analyzer |
| Zig | zls |

They stay off while the [LSP](https://packagecontrol.io/packages/LSP) package is enabled. Restart Sublime after you disable it.

**Completion** says what the chosen entry does. Ctrl+Space shows its code, until you press it again. While you type a call, you see its parameters.

![Completion](screenshot-lsp-completion.png)

**Hover** shows the declaration of a name, with a link to its code, or what is wrong and how to fix it. All errors are in the [Problems tab](feat-problems.md).

![An error and its fix](screenshot-lsp-error.png)

**Right-click** has Goto Definition, References and Implementation, Find All References, Rename and Fix.
Find All References and Rename open a tab in the side bar, that is there until you close it.

![Rename](screenshot-lsp-rename.png)

The command palette has the rest: Goto Type Definition, Format File, and restarting the servers.

| Key | |
|---|---|
| Ctrl+Space | in the completion list: show the code, or hide it |
| F12 | definition |
| Shift+F12 | references |
| Ctrl+R | symbols of the file |
| Ctrl+Shift+R | symbols of the project |

## Settings

**Preferences > Package Settings > Sublime Ex**, or `"lsp"` in a project file. Write only what is different:

```json
"lsp": {
    "zig": { "cmd": ["/path/to/zls"] },
    "c": { "enabled": false }
}
```

To turn off a part:

```json
"lsp_completion": false,
"lsp_parameters": false
```

In Sublime's own settings, `"show_definitions": false` turns off the popup under the mouse, and `"show_errors_inline": false` the errors after their line.

Names are colored by the server if your color scheme has a rule for `meta.semantic-token` with a background.
