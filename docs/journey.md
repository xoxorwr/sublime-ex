# Sublime Text UI mod: notes

Target: build 4215, Linux x86-64, X11. Addresses are RVAs. "?" = inferred.

**Goal:** side bar tabs (Files/Search), terminal panel with tabs, drag a tab to
split with a drop preview.

## Rules
- Original LD_PRELOAD hook; never modify the binary or paste decompiled code.
- Draw via Sublime's render context/controls, so OpenGL and software both work.
- Prefer the plugin API for actions (`set_layout`, `move_sheets_to_group`), never for input: it is too
  limited, which is why this mod exists. Keys and mouse come from the window hook (`on_event`).
- Use what Sublime has inside (window events, controls, functions) before the system's. A new function in `os.h`
  is the last resort: each has to be written again for every system. Check this file and the binary first.
- Verify the build before patching. Do not revive the old `st-hook`.

## Source
| Folder | Job |
|---|---|
| `src/core/` | data and text helpers. No Sublime, no OS calls |
| `src/ui/` | tab strip, panes, drag to split, widgets, icons, palette |
| `src/search/` | the search panel: state / run / filters / replace / rows / keyboard / view, undo, history, git letters; and the References tab, with the same rows (`tree.h`) |
| `src/term/` | the terminal: session, drawing, input, links; shown by the panel (`panel.c`) or a Sublime tab (`tab.c`) |
| `src/run/` | the Run tab: sessions, debuggers, panel |
| `src/problems/` | the Problems tab: reads what compilers print, keeps the list, draws it |
| `src/host/` | Sublime itself: `sublime.h` is the interface, `linux_x64_4215.h` every address and layout, `finder.c` runs Sublime's file search |
| `src/os/` | `os.h` is the interface; `posix.c` (shared with macOS), `linux.c` (ELF, GTK) |
| `src/main.c` | connects them |
| `src/settings/` | the Settings tab |
| `src/code/` | the code panels at the completion list and at a call; sticky scroll |
| `plugin/` | Sublime API calls only; keep all other logic in C. Except the language client, see there |

Memory: things that go away together share an arena (`core/arena.h`): a result set, the rows, a search,
a replace, an undo step. An object can be in its own arena; `arena_free` allows that. Text needed only
while drawing goes in `scratch`. malloc is for what lives on its own: terminals, panel groups, icons, posted messages.
Lists of windows (`bars`, `panels`) take a place when first drawn, as only then is the window known that frees it.
`make check` runs with AddressSanitizer, which also catches use of emptied arenas.

Outside `host/` and `os/`: no addresses, no system headers, paths with `/`.
`make port-check` compiles the rest for Windows (mingw-w64) and macOS (zig).

## Porting
To a new build: a new address header in `src/host/`, chosen in `build.h`. RTTI class
names survive: `python3 -I tools/vtables.py BINARY CLASS...`
(the vtable with the most slots is the primary one).
To a new system, also:
- `src/os/`: Windows needs all of `os.h`; macOS only what `linux.c` does.
- `plugin/lib/ipc.py`: Python 3.8 has no Unix sockets on Windows.
- A way to load the library: `run.sh` uses LD_PRELOAD.
- Expect other slot numbers (MSVC vtables), object layouts, and modifier keys on macOS.
  C++ strings and maps also differ on Windows (`cxx_string`, `map_node`).

## Map
| What | Where |
|---|---|
| Window draw | `window_impl` 0x94cf78 slot 28; thunk in 0x94d0c8 slot 3 |
| Draw args | this, context, rects?, count?, area rect by value |
| Window input | same vtables, slot 27; thunk slot 2: `(this, event*)`, returns handled |
| Event | type +0 (2 button, 3 motion, 9 destroyed), x/y doubles +0x10/+0x18, button +0x28 (1 left, 2 right, 3 middle), pressed +0x2c, mods +0x30 (button events only, garbage in the others: use `mods_held`) |
| Key event | type 0: pressed +0x10 (low byte), key +0x14, mods +0x18 (shift 0x20, ctrl 0x40, alt 0x80). Type 1: codepoint +0x10. Return 0 for a printable key to get its type 1 |
| Wheel event | type 6: dy double +0x28, positive is down |
| Render contexts | skia 0x94dc58, GL 0x94df88; same 31 slots |
| Fill rect | context slot 2: rect (4 doubles), 48-byte paint, both by value |
| Paint | color at +0 (4 bytes), texture id? at +4, rest zero for solid |
| Control | bounds +0xc0 (l,t,r,b doubles), window? +0x28 |
| Control slots | 29 draw, 30 draw again after the children (scroll shadows), 43 layout, 35 size limits? |
| `pane_container_control` 0x92de58 | tab strip +0x130, sheets +0x140 |
| Transform | context: x, y, scale x, scale y doubles; skia +0x20, GL +0x40 |
| Repaint | window_impl +0x18 -> +0x28 = GtkWidget, `gtk_widget_queue_draw` |
| Label text | `label_control` 0x9462d0 slot 29: font lookup 0x6706fa on +0x110; font +0x28 is the shaper, its slot 4 `(utf8, len)` returns a glyph run (floats: width +0, height +4); drawn by 0x67b9c8 `(ctx, font, run, rgba, shadow_rgba?, x, y, ...)` |
| Control tree | parent +0x30, first child +0x38, last +0x40, next sibling +0x48; every control's slot 0 is 0x681830 |
| Tab bar | pane +0x130 `sheet_tab_header_control` > scroll area > viewport > tabset > `sheet_tab_control` 0x9355e8 > label, `tab_close_button` 0x948c40 |
| Root | window slot 12: `title_bar_control`, its +0x40 = `edit_window` 0x929d20 |
| Side bar | `edit_window` +0x280 (hidden: its right edge is at 0) = themed_container_control 0x96b880 > scroll area > viewport > tree > row > label |
| Focus | 0x663bf4(control, NULL) gives it, telling who lost and got it; the status bar is a child of `edit_window`, 0x936658 |
| Relayout | 0x47512e(control) marks it; 0x47515a(control, rect) sets bounds |

## Drag to split (done)
`src/ui/panes.c` tracks panes as they draw; `drag.c` shows the preview and picks the zone.
Only tab strips accept tabs; elsewhere Sublime tears them off. So on drop we send
the release at the drag origin, then message `plugin/stmod.py` over the datagram
socket `$STMOD_SOCKET`; it calls `set_layout` + `move_sheets_to_group`.
The plugin closes a pane emptied by the drop, or by closing its last tab (`panes.closed`). For drops Sublime handles itself (tab
bars, tear-off) we send `grab` when the drag starts and `released` after it. Only the grabbed tab moves, even
with several selected. Checked: side bar open, GDK_SCALE=2, drop outside the
window (native tear-off), wrong build (hook disables itself).
Software rendering only repaints damage, hence the explicit repaint.
Tests: `test/split_test.py` (geometry), `test/zone.sh` (`DROP="x y"` or `click`).

## Search (done)
Sublime's own Find in Files code, called directly, without its panel. Each search has a
number: C sends `project GEN IGNORE`, the plugin answers `W GEN` + folders, open files,
copies of unsaved ones and excluded patterns, then `host_search` starts. Results come on
the main thread. `find.lock` guards what the replace and git threads share.
Replace: `confirm GEN text`, the plugin's dialog, `Y GEN` + project, then a thread
takes the results and rewrites files. It skips files that changed since the search
or have unsaved edits.
Tests: `make check`, then `search.sh`, `filters.sh`, `select.sh`, `toggles.sh`,
`stress.sh` (FOLDER=/usr/include), `replace.sh` (set FOLDER;
replace.sh modifies it). Dialogs in Xephyr need a click: no window manager.

The panel follows VS Code: click previews, double click opens, Down goes from the
query to the list (F_LIST), Delete dismisses, a single match is replaced without
asking. After a replace the search runs again with `find.keep` set, which keeps the
scroll position and dismissals. Tours: `test/panel.sh`, `test/gaps.sh` (change FOLDER).
Undo keeps the old contents in memory and restores a file only if it still hashes to
what we wrote.

How Sublime's search works (`src/host/finder.c`):
- `search_files(spec)` 0x5d50f3 queues a task and returns. It lists files, compiles the
  pattern, searches on several threads, and posts everything to the main thread.
- The spec holds the query, folders, files, filters and unsaved texts; layout in the
  address header. Its byte +0xb8 cancels. Ours to free, after the last call.
- The handler at +0x110 is any object with 6 slots: 2 start, 3 result, 4 done, 5 error
  (4 follows). Sublime's are `replace_results_handler` 0x932f80 and 0x932f18. A result is
  freed after slot 3 returns. The panel's 0x5cb3b4 shows how a spec is filled in.
- Filters: `*` also matches `/`; see `filters.c`.
- `$1`: 0x4302d7 builds the pattern, 0x413940 compiles, 0x368270 replaces all in a string.
- We stop at 5000 matches. Compared with `rg --hidden` on /usr/include: same matches.
Tried and dropped: ripgrep (not everyone has it), our own engine on PCRE2 (only Linux
has that in Sublime's process), driving the panel with commands (closes other panels).

## Keys (done)
When the terminal or a side bar field has the keys, Sublime's focus goes to its status bar,
which ignores it (`focus_take`), and back to the file after (`focus_return`). So the cursor
stops, and `save_on_focus_lost` and plugins see it. `keys.c` decides, around every key and
click: focus moved by Sublime (palette, new file) means our part gives the keys up, except
in the results list and the Run tab's fields, where previews and the debugger move it. A hidden side bar can't have them.
The find box is over its file, which keeps the focus.
Tests: `keys.sh`, `keys_empty.sh`, `keys_windows.sh`.

## Pitfalls
- A drop replays the release at the press position, so only start a drag on a tab
  itself (`on_tab`): on its close button the tab would close. Test: `test/empty.sh`.
- Side bar rows are not children in screen order. Headings are `header_label_control`
  0x9450e8, entries `fading_label_control` 0x9346b0; tell them apart by that.
- An emptied group is not empty to the API: it gets a blank transient sheet.
- No font characters as icons: some fonts clip or lack them. Add a shape to `icons.c`.
- Never assume a control's type from its position: check `is_label()` or the
  vtable first. Splitting changes the side bar rows (Open Files becomes Group 1/2),
  and reading a font from a non-label crashed. Regression test: `test/groups.sh`
  with `OPEN_FILES=1 FOLDER=...`.
- All our parts take font and colors from `ui_skin`: the side bar's. Scroll bars take the
  color Sublime last filled one with (`theme_thumb`); terminals and drags the scheme's.
- Never hardcode UI colors: `src/ui/palette.c` derives them from the side bar's native
  fill and label colors plus the scheme's accent, and enforces contrast. Check with
  `MY_THEME=1` (copies the user's theme) and a light theme; `test/select.sh`.
- Crashes: `coredumpctl list`, then gdb on the dump; stmod.so has symbols.

## Terminal (done)
`src/term/` on ghostty's `libghostty-vt`, built by `tools/ghostty.sh` (pinned commit) and
linked in statically. A thread reads the shell; drawing and keys are on the main thread.
- We draw the cells, so 24-bit colors need no generated color scheme. The plugin sends the
  16 base colors, the font and the editor's character width (`T`, see `look_set`).
- Each character is drawn in its own cell, smaller if too wide: fallback glyphs often are.
  Boxes and blocks are shapes (`glyphs.c`), so they join.
- The panel hooks the layout (43) and draw (29) slots of `edit_window` and shrinks the
  grid of panes (+0x258). Sublime's own panels stay below it, overlays above.
- Every control has its focused child at +0x58; from the root, that leads to the one that
  gets keys (`host_focus`). See Keys for who has them.
- A terminal does not know where it is shown: `changed` and `panel` point to its holder, and
  `view.c` draws it and takes input for both. Dragging only changes the holder.
- The panel is split by a tree of groups (`groups.c`), each with its own tabs. The leaves
  keep their address when the tree changes, so `spot`s can point to them.
- Before a resize drop the selection and the last click (`term_unselect`): Ghostty keeps the
  blank rows they point to and scrolls the prompt away.
- Never tell bash it has 2 columns: its `$ ` then fills the line and each resize leaves
  another one behind. `view_fit` keeps to 10 and cuts off the rest.
- In a tab: C sends `detach ID side x y`, the plugin opens an empty tab named `Terminal ID`,
  and the sheet with that name (+0x128) gets the terminal. View ids are not in the sheet.
  We draw in place of its text (`sheet_text_control`) and hide the rest of its box.
  `dock`, `end`: the plugin closes the tab. It sends `E ID` when a tab was closed, since
  Sublime frees sheets late. Tabs restored after a restart are closed (`terminals.close_old`).
- The panel is not a group, as groups cannot be hidden without other plugins noticing.
- `panes[]` can hold a freed pane until the next draw: check `pane_alive`.
- Fonts: 0x6b9044 `(face, flags, size)`; flag 1 bold, 2 italic.
- Ctrl/Alt+F-keys, Ctrl+Shift+letters and Super go to Sublime, or its bindings (such as
  the one that hides the panel) would not work from the terminal.
- Sublime repeats the last mouse position it saw after each layout. When a drag changes the
  layout, let it see the motion events (return -1), or it undoes the drag, forever.
- Resizes reach the shell at most every 50 ms: bash prints its whole prompt again when a
  second one interrupts its redraw.
Tests: `test/term*.sh`; bind `` alt+` `` to `stmod_terminal` and alt+shift+f12 to it with `hide` in OUTDIR's user keymap first.

## Find box (done)
`src/widget/` draws the box and takes its keys; `plugin/lib/finder.py` finds, selects and
replaces. Each change sends `find ID what options width height`, query, replacement; the
answer is `S ID total at drop within`. `V ID f|r|c` opens (over the focused view) or closes it.
- It is drawn in slot 30 of the sheet's box. Slot 29 comes before the text, so it is covered.
- It has the side bar's font and colors (`ui_skin`), not those of the color scheme.
- The view keeps Sublime's focus; the box takes keys before it (`gets_keys`).
- Change the selection only in a text command, or Sublime leaves old carets on the screen.
- `find_all` with LITERAL and WHOLEWORD finds nothing in 4215: `pattern` makes a regex.
- `view.replace` thousands of times is quadratic: `joined` makes at most about 1000 edits.
- After an edit the matches are `stale` until the next search; do not use their positions.
- A match under the box: scroll it out, or at the top of the file move the box (`drop`).
Tests: `test/find*.sh`; bind ctrl+f and ctrl+h as in `feat-find.md` in OUTDIR's user keymap.

## Run tab
`src/run/` keeps the sessions, talks to debuggers and draws; `plugin/lib/runner.py` reads the targets, owns the
breakpoints (as regions, so they move with the text) and marks lines. We speak DAP (Debug Adapter Protocol, JSON over
a pipe) to a debugger program, so languages and systems are its concern. The plugin writes the whole `launch` request.

- Building is Sublime's: build systems, Ctrl+B, its list. Ours is only what it lacks: the programs to start (`run`), each with
  the name of a build system. Both in one list was tried and dropped, as it needed exceptions for what only builds or only runs.
- `"target": "stmod_build"` makes Sublime call us with the settings of a build system, but not its name: the plugin finds that
  by the command. A build, from there or from the hammer, is a session that only builds. It uses the terminal of the target
  with that name, or "name build" while a program runs there.
- Sublime reads build systems only from an open project; the Run tab also finds the project file of a folder.
- Each session has its own debugger process, connection, terminal and arenas; what belongs to one stop is in
  a `stop`, and replies are tagged with its number so that late ones are dropped.
- The panel shows the last stop until all replies about the new one are in (`session_shown`), else it flashes at every step.
- A value is marked as changed only after one step in the same call (`follow`): elsewhere the same name is another variable.
- A session lives as long as its terminal tab: an ended one is hidden, and used again for the same target.
- Each window has a `workspace`: project, breakpoints, sessions, watches. Breakpoints are kept per project folder.
  The plugin sends its window id; `numbered` ties it to the window with the focus, as the API has no handle for it.
- Choosing a session moves buttons, variables, terminal and editor. One that stops is chosen only if the current one is
  not paused; else it is only marked.
- Clickable things point into sessions, so `run_changed` forgets them on every change until the next drawing.

lldb-dap 23.1:
- Start it by its full path: for `"console": "integratedTerminal"` it sends us `runInTerminal`, whose `args` run that
  same path. We run them in the terminal and answer with the `processId`.
- Order: `initialize`, `launch` (answered late), the event `initialized`, `setBreakpoints` per file, `configurationDone`.
- It clears the terminal before the program starts; `term.keep` leaves that out, as it would hide compiler warnings.
- With `DEBUGINFOD_URLS` set it downloads symbols of system libraries first, for minutes: we unset it.
- It needs a session of its own and default signals, and must not inherit Sublime's open files.

lldb has no names for D functions: `customFrameFormat` gets us the raw ones, and `dlang.c` reads them (checked against `c++filt -s dlang`).

Before a start the hook asks the plugin to save (`saving`, answered by `G V`), so that builds and breakpoints fit the text.

gdb reads the program only after `configurationDone`, and complains about each breakpoint before, so we also pass it as an argument.
It runs the program itself and sends its output as events, so the program has no terminal.

`STMOD_TEST_DAP=1` logs all messages. Tests: `test/run*.sh`; each says what its FOLDER needs.
Later, maybe: values at line ends, pausing all when one stops, following child processes.

## Problems tab
`read.c` finds problems in raw output, `problems.c` keeps a list per window, `plugin/lib/problems.py` marks them in files.
- Only builds of the Run tab count (`problems_build` to `problems_built`): the project says what a build is. Reading all
  terminals was tried and dropped, as it has to guess what is a build, and of which project.
- Only a file that exists counts, looked up from where the build runs and the folders `make` says it enters.
- D prints no column: it is taken from the `^` two lines below. Rust has the place on the next line, Go no "error".
- A build is known by its command and folder. Each problem has a bit for every build that found it, and goes when one of
  them starts again: what is still wrong is found again. So a good build of one target leaves the errors of another.
- What else is said about a problem follows it in the list as notes, shown while it is chosen. One without a line is only
  a text (`P_DETAIL`): the words in Rust's drawing and its help, Go's have and want.
- `make check` reads samples of what real compilers print. Tests: `problems.sh`, `problems_two.sh`; `test/broken` has the errors.
- The list goes to the plugin in a file, as it can be longer than a message. The marks move with the text, so the plugin
  knows where a problem is now (`show`).
- Sublime does not ask plugins about a key's `context` while a terminal has the keys, so `view.c` handles F8 and the debugger's keys itself (`sometimes`).

## Language servers
`plugin/lib/lsp.py` talks to a server, `language.py` keeps servers and files in step; `complete`, `parameters`, `hover`, `names`
(references, rename, symbols) and `colors` are what one sees. In Python, unlike the rest: nearly every step reads or changes a view,
and it needs only pipes and JSON, which are the same on every system. C draws, and has the lists (Problems, Search).
- The completion list is Sublime's. The API does not tell which entry is chosen, so `host_completion` reads it from the list; ours are
  commands with a number (`stmod_complete`). `code.c` draws the panel next to it.
- A row is `labelDetails` as the protocol says: `detail` right after the label, `description` at the right edge. Sublime draws a row
  in one color, so `row_draw` lets it draw the name only and adds the rest, dim (`filter_label_control`, `AT_ROW_TEXT`).
- Protocol: `A` panels, `B L` errors, `B N` notes, `R` references or a rename, `I` what became of it; back come `chosen`, `code_go`, `call_over`, `rename`.
- The code of an entry: servers do not tell where it is, so we ask for the symbol by name and compare scope and parameters.
  If several fit, the text of the server is shown.
- `goto_definition` and `goto_reference` are overridden by classes with their names, so menu and keys stay Sublime's.
- An error from a server and the same one from a build are one line. A server's errors go when it says so, a build's with the next build.
- Servers name no places to rename without a new name: we ask with a made-up one, then again with the real one.
- Colors: a region colors text only if the scheme's rule has a background too, hence `_wanted`.
- `pathname2url` has a `//` of its own since Python 3.14. A file with two addresses is two files to a server.
- Hidden output panels fire selection events: skip views with `element()`. Set `region` of phantoms before updating them, or they double.
- clangd reads headers from disk: after a rename its errors in other files go only once the headers are saved.
- dls needs a `dls.json` with `importPaths` to look into other files.
Tests: `test/lsp.sh`.

## Testing
`make && test/render.sh none|opengl OUTDIR` (Xephyr, throwaway config).
Test windows must stay on workspace 2 and never take focus; render.sh enforces it
(it also stops if the user changes focus while it starts: just rerun).

Pass an input script (`test/drag.sh`, `test/panes.sh`) as the third argument.

Native tab drag already detaches a floating tab; the window gets motion events
throughout, then the release.

Verified: fill rect draws identically in software and OpenGL. Color bytes are RGBA.

## Sticky scroll
`plugin/lib/sticky.py` finds the blocks and tells where they are; `src/code/sticky.c` picks the lines while drawing, so they do not lag.
- Blocks: `textDocument/foldingRange` if the server has it (clangd and dls do, ols does not), else indentation. While typing, the
  last ones stay until the server answers. clangd gets `#if`/`#else` right, but not a macro that hides a brace.
- Sublime draws them: the draw function of `sheet_text_control` takes the area to draw, so `text_draw_at` moves and clips the context
  and calls it again. Scroll position: the top of its bounds, negative.
- Folds, wrapping and phantoms change the height of the text; then the hook asks for the places again (`sticky_moved`).
- The caret stays clear of the lines with Sublime's `scroll_context_lines`, set on the view to what is shown (`sticky_room`).
  It works at the bottom of the view as well.
- A sheet does not hold the id of its view, so the first message also has a place on the screen.

## Settings
`plugin/lib/settings.py` reads what the packages declare, with the comments as explanations, and changes the user's files.
- `save_settings` keeps comments and order, but writes a moment later and leaves an erased setting as a comment, one more each time.
  So we take it out of the text ourselves, and make changes one after the other.
- The values to choose from come from the comments (`choices`); few are written down by us. So are the groups of Sublime's own settings.
- Files named like a syntax hold what the language changes; only settings that Sublime does not have are shown from them.
Tests: `test/settings.sh`.
