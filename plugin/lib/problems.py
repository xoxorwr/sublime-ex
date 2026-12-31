"""Marks what compilers complain about in the files. The hook finds it, and has the list."""
import html
import json
import os
import re

import sublime

from . import ipc

ERROR, WARNING, NOTE = range(3)
LOOKS = {ERROR: ("region.redish", "error", "--redish"), WARNING: ("region.yellowish", "warning", "--yellowish")}
MAX_MARKS = 200  # in a file
_lists = {}   # window: [[path, line, column or 0, kind, text, whether it is from a language server, so of the text as it is now]]
_texts = {}   # view: its messages at the ends of lines
_marks = {}   # view: {problem: number of its mark}


def _in(window):
    return _lists.get(window.id(), []) if window else []


def update(ident, path):
    """The list of a window has changed. It is in a file, as it can be long; no file: it is empty."""
    found = []
    if path:
        with open(path, encoding="utf-8", errors="replace") as f:
            found = json.load(f)
        os.unlink(path)
    window = sublime.Window(ident)
    files = {p[0] for p in _in(window)} | {p[0] for p in found}
    _lists[ident] = found
    for view in window.views(include_transient=True):
        if view.file_name() in files:
            decorate(view)
        status(view)


def start():
    prefs = sublime.load_settings("Preferences.sublime-settings")
    was = [prefs.get("show_errors_inline")]

    def changed():
        if prefs.get("show_errors_inline") != was[0]:
            was[0] = prefs.get("show_errors_inline")
            for window in sublime.windows():
                for view in window.views():
                    if _marks.get(view.id()):
                        decorate(view)
    prefs.clear_on_change("stmod_inline")
    prefs.add_on_change("stmod_inline", changed)


def _place(view, line, col):
    """The word that a problem is about, or the line."""
    all = view.line(view.text_point(line - 1, 0))
    at = min(all.a + len(view.substr(all).encode("utf-8")[:max(col - 1, 0)].decode("utf-8", "ignore")), all.b)  # columns are bytes
    rest = view.substr(sublime.Region(at, all.b))
    if not col or not rest.strip():
        at = all.a
        rest = view.substr(all)
        return sublime.Region(at + len(rest) - len(rest.lstrip()), all.b)
    if re.match(r"\.\w", rest):  # D points at the dot
        at += 1
        rest = rest[1:]
    return sublime.Region(at, at + len(re.match(r"\w+|\"[^\"]*\"|\s*\S", rest).group()))


def decorate(view, moved=True):
    """Draw the problems of a file: underlined, marked in the gutter, and the message after the line. moved: those of the
    last build are where their text is now; not if the file was read again."""
    if view.is_loading():
        return
    old = _marks.get(view.id(), {}) if moved else {}
    old = {key: view.get_regions("stmod_problem_%d" % n) for key, n in old.items()}
    texts, lines, marks, inline = [], set(), 0, view.settings().get("show_errors_inline", True)
    now = {}
    for path, line, col, kind, text, live in _in(view.window()):
        if path != view.file_name() or kind == NOTE or marks == MAX_MARKS:
            continue
        scope, icon, color = LOOKS[kind]
        key = line, col, kind, text
        place = not live and next(iter(old.get(key, ())), None) or _place(view, line, col)
        now[key] = marks
        view.add_regions("stmod_problem_%d" % marks, [place], scope, "Packages/stmod/icons/%s.png" % icon,
                         sublime.DRAW_NO_FILL | sublime.DRAW_NO_OUTLINE | sublime.DRAW_SQUIGGLY_UNDERLINE)
        marks += 1
        end = view.line(place).b
        if end in lines or not inline:
            continue
        lines.add(end)
        room = int((view.viewport_extent()[0] - view.text_to_layout(end)[0]) / (view.em_width() or 8)) - 10  # or the file gets wider
        if room < 10:
            continue
        shown = text if len(text) <= room else text[:room - 1] + "…"
        look = "<body id='stmod'><style>div { padding-left: 2em; color: color(var(%s) alpha(0.75)); }</style><div>%s</div></body>"
        texts.append(sublime.Phantom(sublime.Region(end), look % (color, html.escape(shown).replace(" ", "&nbsp;")), sublime.LAYOUT_INLINE))
    for i in range(marks, view.settings().get("stmod_problems", 0)):
        view.erase_regions("stmod_problem_%d" % i)
    view.settings().set("stmod_problems", marks)
    _marks[view.id()] = now
    if texts or view.id() in _texts:
        _texts.setdefault(view.id(), sublime.PhantomSet(view, "stmod_problems")).update(texts)


def modified(view):
    """The message of a line that is being changed would be in the middle of the new text, and may not be true any more."""
    texts = _texts.get(view.id())
    if not texts or not texts.phantoms:
        return
    rows, left = {view.rowcol(r.b)[0] for r in view.sel()}, []
    for p in texts.phantoms:
        at = view.query_phantom(p.id)
        if at and view.rowcol(at[0].a)[0] not in rows:
            p.region = at[0]  # or it counts as another one
            left.append(p)
    if len(left) != len(texts.phantoms):
        texts.update(left)


def status(view):
    kinds = [p[3] for p in _in(view.window())]
    count = lambda kind, name: "%d %s%s" % (kinds.count(kind), name, "" if kinds.count(kind) == 1 else "s") if kind in kinds else ""
    text = ", ".join(filter(None, (count(ERROR, "error"), count(WARNING, "warning"))))
    if text:
        view.set_status("stmod_problems", text)
    else:
        view.erase_status("stmod_problems")


def closed(view):
    _texts.pop(view.id(), None)
    _marks.pop(view.id(), None)


def show(ident, index):
    """Go to a problem: where it is now, if the file was edited since."""
    window = sublime.Window(ident)
    found = _in(window)
    if index >= len(found):
        return
    path, line, col, kind, *_ = found[index]
    view = window.find_open_file(path)
    if view and kind != NOTE:
        mark = sum(1 for p in found[:index] if p[0] == path and p[3] != NOTE)
        places = view.get_regions("stmod_problem_%d" % mark)
        if places:
            row, at = view.rowcol(places[0].begin())
            line, col = row + 1, at + 1
    window.open_file("%s:%d:%d" % (path, line, max(col, 1)), sublime.ENCODED_POSITION | sublime.TRANSIENT)


def any_in(window):
    return any(p[3] != NOTE for p in _in(window))


def step(forward):
    ipc.send("B +" if forward else "B -")
