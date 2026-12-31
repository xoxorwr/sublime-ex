"""Sublime API calls for the UI mod, which does everything else."""
import fnmatch
import os
import tempfile
import webbrowser

import sublime
import sublime_plugin

from .lib import complete, finder, hover, ipc, names, panes, parameters, problems, runner, settings, sticky, terminals


def project(window):
    """Folders, then open files; those with unsaved edits first."""
    files = [(not v.is_dirty(), v.file_name()) for v in window.views() if v.file_name()]
    lines = ["D" + f for f in window.folders()]
    return "\n".join(lines + [("O" if saved else "M") + f for saved, f in sorted(set(files))])


def unsaved_texts(window):
    """The files with unsaved edits, and temporary copies of them that the hook deletes."""
    lines, seen = [], set()
    for v in window.views():
        if v.is_dirty() and v.file_name() and v.file_name() not in seen:
            seen.add(v.file_name())
            fd, path = tempfile.mkstemp(prefix="stmod-text-", dir=os.path.dirname(os.environ["STMOD_SOCKET"]))
            with open(fd, "w", encoding="utf-8", errors="replace", newline="") as f:
                f.write(v.substr(sublime.Region(0, v.size())))
            lines += ["M" + v.file_name(), "T" + path]
    return lines


def excluded(window):
    """Files (X) and folders (N) to skip, from the settings and the project."""
    view = window.active_view()
    settings = view.settings() if view else sublime.load_settings("Preferences.sublime-settings")
    keys = {"file_exclude_patterns": "X", "binary_file_patterns": "X", "folder_exclude_patterns": "N"}
    lines = [kind + p for key, kind in keys.items() for p in settings.get(key) or []]
    for path, folder in zip(window.folders(), (window.project_data() or {}).get("folders", [])):
        for key, kind in keys.items():
            for p in folder.get(key, []):
                lines += [kind + path + "/" + p.lstrip("/"), kind + path + "/*/" + p.lstrip("/")]
    return lines


def search_project(window, ignore):
    lines = [l for l in project(window).split("\n") if l[:1] != "M"] + unsaved_texts(window)
    return "\n".join(lines + (excluded(window) if ignore else []))


def folder_of(window):
    """Where a new terminal starts."""
    path = window.active_view() and window.active_view().file_name()
    inside = [f for f in window.folders() if path and path.startswith(f + os.sep)]
    return (inside or window.folders() or [os.path.dirname(path) if path else os.path.expanduser("~")])[0]


def show_results(window, path, query):
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    os.unlink(path)
    view = window.new_file()
    view.set_name("Search: " + query)
    view.set_scratch(True)
    view.assign_syntax("Packages/Default/Find Results.hidden-tmLanguage")
    view.settings().set("result_file_regex", r"^([^ \t].*):$")
    view.settings().set("result_line_regex", r"^ +([0-9]+):")
    view.run_command("append", {"characters": text})


def seek(window, path, line):
    """Opens a file that a terminal names, but that is not in its folder. Lists them if there are several."""
    skip = sublime.load_settings("Preferences.sublime-settings").get("folder_exclude_patterns", [])
    ends = "/" + os.path.basename(path)
    found = []
    for folder in window.folders():
        for at, dirs, files in os.walk(folder):
            dirs[:] = sorted(d for d in dirs if not any(fnmatch.fnmatch(d, s) for s in skip))
            if ends[1:] in files and at + ends not in found:
                found.append(at + ends)
    exact = os.path.normpath(path).replace("../", "")
    found = [f for f in found if f.endswith("/" + exact)] or found  # with its folders, if it has any
    go = lambda i: i >= 0 and window.open_file("%s:%s" % (found[i], line), sublime.ENCODED_POSITION)
    if len(found) > 1:
        top = os.path.commonpath(window.folders())
        window.show_quick_panel([os.path.relpath(f, top) for f in found], go, placeholder="%s:%s" % (ends[1:], line))
    elif found:
        go(0)
    else:
        window.status_message("%s is not in this project" % ends[1:])


def handle(msg):
    window = sublime.active_window()
    kind, _, rest = msg.partition(" ")
    if kind == "drop":
        side, *at = rest.split()
        panes.drop(side, *map(float, at))
    elif kind == "grab":
        panes.grab(*map(float, rest.split()))
    elif kind == "released":
        sublime.set_timeout(panes.released, 50)  # once the tab has moved
    elif kind == "project":
        gen, ignore = rest.split()
        text = search_project(window, ignore == "1")
        if not ipc.send("W %s\n%s" % (gen, text)):  # nobody there to delete the copies
            for line in text.split("\n"):
                if line[:1] == "T":
                    os.unlink(line[1:])
    elif kind in ("confirm", "apply"):
        gen, _, text = rest.partition(" ")
        if kind == "apply" or sublime.ok_cancel_dialog(text, "Replace"):
            ipc.send("Y %s\n%s" % (gen, project(window)))
    elif kind == "error":
        sublime.error_message(rest)
    elif kind == "editor":
        show_results(window, *rest.split("\n", 1))
    elif kind == "terminal":
        ipc.send("N " + folder_of(window))
    elif kind == "detach":
        ident, side, x, y = rest.split()
        terminals.open_tab(window, int(ident), side, float(x), float(y))
    elif kind == "find":
        finder.message(rest)
    elif kind == "title":
        ident, _, name = rest.partition(" ")
        terminals.rename(int(ident), name)
    elif kind in ("dock", "end"):
        terminals.close(int(rest))
        if kind == "dock":
            sublime.set_timeout(lambda: ipc.send("K "), 50)  # its pane may close too
    elif kind == "problems":
        ident, _, path = rest.partition(" ")
        problems.update(int(ident), path)
    elif kind == "problem":
        problems.show(*map(int, rest.split()))
    elif kind == "marks":
        hover.value_changed()
        runner.marks(rest)
    elif kind == "point":
        what, line, path = rest.split(" ", 2)
        runner.point(what, int(line), path)
    elif kind == "hover":
        hover.value(rest)
    elif kind == "saving":
        runner.save(int(rest))
    elif kind == "targets":
        runner.edit_targets(window)
    elif kind == "chosen":
        complete.chosen(int(rest))
    elif kind == "rename":
        names.apply_rename(rest)
    elif kind == "code_go":
        complete.go(int(rest))
    elif kind.startswith("setting_"):
        settings.message(kind[8:], rest)
    elif kind.startswith("sticky_"):
        sticky.message(kind[7:], *map(int, rest.split()))
    elif kind == "call_over":
        parameters.hide()
    elif kind == "lsp_settings":
        sublime.run_command("edit_settings", {"base_file": "${packages}/%s/sublime-ex.sublime-settings" % __package__,
                                              "default": '{\n\t"lsp": {\n\t\t$0\n\t}\n}\n'})
    elif kind == "url":
        webbrowser.open(rest)
    elif kind == "seek":
        line, path = rest.split(" ", 1)
        sublime.set_timeout_async(lambda: seek(window, path, line))
    elif kind == "open":
        preview, line, col, path = rest.split(" ", 3)
        flags = sublime.ENCODED_POSITION | (sublime.TRANSIENT if preview == "1" else 0)
        window.open_file("%s:%s:%s" % (path, line, col), flags)


_colors = None
_look = None


def solid(color, back):
    """rrggbb of a color that may be see-through."""
    part = lambda c, i: int(c[i:i + 2], 16)
    alpha = part(color, 7) / 255 if len(color) == 9 else 1
    return "".join("%02x" % round(part(color, i) * alpha + part(back, i) * (1 - alpha)) for i in (1, 3, 5))


def send_colors(view):
    """Accent and match colors of the color scheme in use."""
    global _colors
    if view is None or view.settings().get("is_widget"):
        return
    style = view.style()
    names = (sublime.ui_info().get("color_scheme") or {}).get("palette") or {}
    back = style.get("background") or "#1e1e1e"
    accent = style.get("accent") or style.get("caret") or "#4c9aff"
    colors = [accent, style.get("find_highlight") or style.get("highlight") or accent, names.get("redish") or "#cd3131",
              names.get("greenish") or "#0dbc79", names.get("yellowish") or "#e5e510", style.get("selection") or accent]
    msg = "C " + " ".join(solid(c, back) for c in colors)
    if msg != _colors and ipc.send(msg):
        _colors = msg


def em_width(prefs):
    """Width of a character in the editor, in pixels."""
    size, window = prefs.get("font_size", 10), sublime.active_window()
    view = window.active_view() if window else None
    if view and view.em_width() > 0:
        return view.em_width() * size / view.settings().get("font_size", size)
    return size * 0.8


def send_look():
    """Colors and font of the terminal."""
    global _look
    colors = (sublime.ui_info().get("color_scheme") or {}).get("palette") or {}
    names = [("background", "1e1e1e"), ("foreground", "d4d4d4"), ("accent", "d4d4d4"), ("redish", "cd3131"), ("greenish", "0dbc79"),
             ("yellowish", "e5e510"), ("bluish", "2472c8"), ("purplish", "bc3fbc"), ("cyanish", "11a8cd")]
    prefs = sublime.load_settings("Preferences.sublime-settings")
    hexes = [(colors.get(name) or "#" + other)[1:7] for name, other in names]
    view = sublime.active_window().active_view() if sublime.active_window() else None
    hexes[2] = solid((view and view.style().get("caret")) or "#" + hexes[1], "#" + hexes[0])  # the cursor
    msg = "T %s %s %s" % (" ".join(hexes), em_width(prefs), prefs.get("font_face", ""))
    if msg != _look and ipc.send(msg):
        _look = msg


class StmodColors(sublime_plugin.EventListener):
    def on_activated(self, view):
        refresh_colors()  # the system may have switched between light and dark
        runner.send()
        problems.status(view)

    def on_load(self, view):
        send_colors(view)
        runner.decorate(view)
        problems.decorate(view)


class StmodPanes(sublime_plugin.EventListener):
    def on_load_project_async(self, window):
        sublime.set_timeout(terminals.close_old, 100)

    def on_pre_close(self, view):
        panes.closing(view)

    def on_close(self, view):
        ident = terminals.number(view)
        if ident:
            ipc.send("E %d" % ident)
        panes.closed(view)
        finder.closed(view)


class StmodFindEvents(sublime_plugin.EventListener):
    def on_modified(self, view):
        finder.modified(view)

    def on_selection_modified(self, view):
        finder.moved(view)

    def on_query_context(self, view, key, operator, operand, match_all):
        if key == "stmod_find_open":
            return finder.is_open(view) == (operand if operator == sublime.OP_EQUAL else not operand)


class StmodStickyEvents(sublime_plugin.EventListener):
    def on_activated(self, view):
        sticky.show_all(view.window())

    def on_modified(self, view):
        sticky.changed(view)

    def on_close(self, view):
        sticky.closed(view)


class StmodRunEvents(sublime_plugin.EventListener):
    def on_hover(self, view, point, zone):
        if zone == sublime.HOVER_TEXT:
            hover.start(view, point)

    def on_modified(self, view):
        runner.modified(view)
        problems.modified(view)
        settings.modified(view)

    def on_reload(self, view):
        runner.reloaded(view)
        problems.decorate(view, moved=False)

    def on_revert(self, view):
        runner.reloaded(view)
        problems.decorate(view, moved=False)

    def on_close(self, view):
        runner.closed(view)
        problems.closed(view)

    def on_post_save(self, view):
        settings.saved(view)
        if view.file_name().endswith(".sublime-project"):
            runner.send()

    def on_text_command(self, view, name, args):
        event = (args or {}).get("event")
        if name != "drag_select" or not event or set(args) != {"event"} or not loaded():
            return None
        line = runner.gutter_line(view, event)
        if line is None:
            return None
        runner.toggle(view, line)
        return "stmod_nothing"

    def on_query_context(self, view, key, operator, operand, match_all):
        has = {"stmod_running": runner.running, "stmod_problems": lambda: problems.any_in(view.window() or sublime.active_window())}.get(key)
        if has:
            return has() == (operand if operator == sublime.OP_EQUAL else not operand)


class StmodNothingCommand(sublime_plugin.TextCommand):
    def run(self, edit, **args):
        pass


class StmodInsertSettingCommand(sublime_plugin.TextCommand):
    def run(self, edit, text):
        settings.insert(self.view, edit, text)


class StmodInsertTargetCommand(sublime_plugin.TextCommand):
    def run(self, edit, empty):
        runner.insert_target(self.view, edit, empty)


class StmodFindApplyCommand(sublime_plugin.TextCommand):
    """Selects or replaces matches; replacing all is one undo step."""

    def run(self, edit):
        finder.apply(self.view, edit)


def one_line(view):
    """The selected text, if it can be looked for."""
    text = view.substr(view.sel()[0]) if view.sel() else ""
    return text if "\n" not in text and len(text.encode("utf-8", "replace")) < 256 else ""


def loaded():
    """Whether Sublime runs with the mod; the plugin alone does nothing."""
    return "STMOD_HOOK_SOCKET" in os.environ


class StmodFindCommand(sublime_plugin.WindowCommand):
    """Find in the view, or with replace, replace. action: next, previous or close."""

    def run(self, replace=False, action=""):
        view = self.window.active_view()
        if action in ("next", "previous"):
            finder.step(view, action == "previous")
        elif action == "close":
            finder.show(view, "c")
        else:
            send_look()
            self.window.focus_view(view)
            finder.show(view, "r" if replace else "f", one_line(view))

    def is_enabled(self, **args):
        view = self.window.active_view()
        return loaded() and view is not None and terminals.number(view) is None


class StmodSearchCommand(sublime_plugin.WindowCommand):
    """Show the side bar search, looking for the selected text if there is any."""

    def run(self):
        self.window.set_sidebar_visible(True)
        if not self.window.folders():  # Sublime hides a side bar with nothing in it
            sublime.status_message("Open a folder to search")
        view = self.window.active_view()
        text = view.substr(view.sel()[0]) if view and view.sel() else ""
        ipc.send("F " + text if text and "\n" not in text and len(text) < 200 else "F")

    def is_enabled(self):
        return loaded()


class StmodSettingsCommand(sublime_plugin.WindowCommand):
    """Show the Settings tab."""

    def run(self):
        self.window.set_sidebar_visible(True)
        ipc.send("Q")

    def is_enabled(self):
        return loaded()


class StmodProblemCommand(sublime_plugin.WindowCommand):
    """Go to the next problem, or to the one before."""

    def run(self, forward=True):
        problems.step(forward)

    def is_enabled(self, **args):
        return loaded() and problems.any_in(self.window)


class StmodTerminalCommand(sublime_plugin.WindowCommand):
    """Go to the terminal, or back to the file; with hide, show or hide it; with new, open another one."""

    def run(self, new=False, hide=False):
        send_look()
        ipc.send(("N " if new else "H " if hide else "P ") + folder_of(self.window))

    def is_enabled(self, **args):
        return loaded()


class StmodRunCommand(sublime_plugin.WindowCommand):
    """what: continue (starts the last target if nothing runs), next, stepIn, stepOut, restart or stop."""

    def run(self, what="continue"):
        runner.send(self.window)
        send_look()
        ipc.send("G D " + what)

    def is_enabled(self, what="continue"):
        return loaded() and (runner.running() or what == "continue")


class StmodBuildCommand(sublime_plugin.WindowCommand):
    """The "target" of a build system that is to run in the terminal; its settings are the arguments."""

    def run(self, **args):
        runner.build(self.window, args)

    def is_enabled(self, **args):
        return loaded()


class StmodBreakpointCommand(sublime_plugin.TextCommand):
    """Adds a breakpoint at the caret, or removes the one there."""

    def run(self, edit):
        runner.toggle(self.view, self.view.rowcol(self.view.sel()[0].b)[0] + 1)

    def is_enabled(self):
        return loaded() and bool(self.view.file_name()) and len(self.view.sel()) > 0


def refresh_colors():
    window = sublime.active_window()
    send_colors(window.active_view() if window else None)
    send_look()


def plugin_loaded():
    ipc.start(handle)
    terminals.close_old()
    prefs = sublime.load_settings("Preferences.sublime-settings")
    for key in ("color_scheme", "theme", "font_face", "font_size"):
        prefs.clear_on_change("stmod_" + key)
        prefs.add_on_change("stmod_" + key, lambda: sublime.set_timeout(refresh_colors, 200))
    refresh_colors()
    runner.load()
    runner.send()
    sticky.start()
    problems.start()
    settings.start()


def plugin_unloaded():
    sticky.stop()
    ipc.stop()
