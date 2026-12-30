"""Tabs that terminals are shown in. They are empty; the hook draws over them."""
import os

import sublime

from . import panes

_KEY = "stmod_terminal"  # setting: [this run of Sublime, number of the terminal]


def _run():
    return os.environ.get("STMOD_HOOK_SOCKET", "")


def _views():
    for window in sublime.windows():
        for view in window.views():
            mark = view.settings().get(_KEY)
            if mark:
                yield view, mark[0], mark[1]


def open_tab(window, ident, side, x, y):
    group = panes.make_room(window, side, x, y)
    if group is None:
        return
    window.focus_group(group)
    view = window.new_file()
    view.set_scratch(True)
    settings = view.settings()
    settings.set(_KEY, [_run(), ident])
    settings.set("show_line_column", "disabled")
    view.set_read_only(True)
    view.set_name("Terminal %d" % ident)  # how the hook finds it


def number(view):
    mark = view.settings().get(_KEY)
    return mark[1] if mark and mark[0] == _run() else None


def rename(ident, name):
    for view, run, number in _views():
        if run == _run() and number == ident:
            view.set_name(name)


def close(ident):
    for view, run, number in list(_views()):
        if run == _run() and number == ident:
            view.close()


def close_old():
    """Sublime restores tabs when it starts, but their shells are gone."""
    for view, run, _ in list(_views()):
        if run != _run():
            view.close()
