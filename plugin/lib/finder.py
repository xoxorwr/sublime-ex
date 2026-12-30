"""Finds and replaces for the box over a view. The hook draws the box and takes its keys."""
import re
import time
from bisect import bisect_left

import sublime

from . import ipc
from .keep_case import keep_case

CASE, WORD, REGEX, KEEP_CASE, WITHIN = 1, 2, 4, 8, 16
_MARKS, _WITHIN, _BEFORE = "stmod_find", "stmod_find_within", "stmod_find_before"
_open = {}  # view id: Finder


class Finder:
    def __init__(self, view):
        self.view = view
        self.query = self.to = ""
        self.options = self.width = self.height = self.drop = 0
        self.matches, self.starts = [], []
        self.origin = 0      # typing looks from here
        self.took = 0        # seconds, the last time
        self.wanted = 0      # number of the latest delayed search
        self.moving = False  # we are changing the text or the selection
        self.stale = False   # the text has changed since

    # What to look for

    def pattern(self):
        flags = 0 if self.options & CASE else sublime.IGNORECASE
        query = self.query
        if self.options & REGEX:
            return query, flags | (sublime.FindFlags.WHOLEWORD if self.options & WORD else 0)
        if not self.options & WORD:
            return query, flags | sublime.LITERAL
        # Sublime finds nothing when asked for whole words in plain text.
        text = re.sub(r"([\\^$.|?*+()\[\]{}])", r"\\\1", query)
        before = r"(?<!\w)" if re.match(r"\w", query) else ""
        return before + text + (r"(?!\w)" if re.search(r"\w$", query) else ""), flags

    def find(self, fmt=None, texts=None):
        within = self.view.get_regions(_WITHIN) if self.options & WITHIN else None
        if not self.query or within == []:
            return []
        return self.view.find_all(*self.pattern(), fmt, texts, within)

    def search(self):
        self.wanted += 1
        self.stale = False
        start = time.time()
        self.matches = self.find()
        self.starts = [m.begin() for m in self.matches]
        self.view.add_regions(_MARKS, self.matches, "region.yellowish", "", sublime.DRAW_NO_FILL | sublime.DRAW_EMPTY | sublime.NO_UNDO)
        self.took = time.time() - start

    def later(self, then):
        """Search now, or in a very large file once the typing pauses."""
        self.wanted += 1
        number = self.wanted

        def run():
            if number == self.wanted and _open.get(self.view.id()) is self:
                self.search()
                then()
        if self.took < 0.03:
            run()
        else:
            sublime.set_timeout(run, int(min(self.took * 4, 0.4) * 1000))

    # Moving between matches

    def current(self):
        """Index of the match that is selected, or -1."""
        sel = self.view.sel()
        if len(sel) != 1:
            return -1
        i = bisect_left(self.starts, sel[0].begin())
        return i if i < len(self.matches) and self.matches[i].end() == sel[0].end() else -1

    def report(self):
        within = bool(self.options & WITHIN)
        ipc.send("S %d %d %d %d %d" % (self.view.id(), len(self.matches), self.current() + 1, self.drop, within))

    def run(self, changes, regions=None):
        """In a command: Sublime does not show a selection changed outside of one."""
        global _job
        self.moving = True
        _job = changes, regions
        self.view.run_command("stmod_find_apply")
        _job = None
        self.moving = False

    def select(self, regions):
        self.run([], regions)

    def go(self, i):
        match = self.matches[i % len(self.matches)]
        self.select([match])
        self.origin = match.begin()
        self.reveal(match)
        self.report()

    def step(self, back):
        if self.stale:
            self.search()
        if not self.matches:
            return self.report()
        i, sel = self.current(), self.view.sel()
        if i >= 0:
            return self.go(i + (-1 if back else 1))
        if back:
            return self.go(bisect_left(self.starts, sel[0].begin() if sel else 0) - 1)
        self.go(bisect_left(self.starts, sel[0].end() if sel else 0))

    def from_origin(self):
        if self.matches:
            return self.go(bisect_left(self.starts, self.origin))
        self.select([self.origin])
        self.report()

    def reveal(self, match):
        """Scroll to it. If the box would hide it, scroll more, or else move the box down."""
        view = self.view
        if not view.visible_region().contains(match):
            view.show_at_center(match, animate=False)
        self.drop = 0
        x, y = view.text_to_layout(match.begin())
        right, bottom = view.text_to_layout(match.end())
        bottom += view.line_height()
        left, top = view.viewport_position()
        if bottom - y <= view.line_height() and right - left < view.viewport_extent()[0] - self.width:
            return
        if y - top >= self.height or bottom <= top:
            return
        above = max(0, y - self.height - view.line_height())
        if above < top:
            view.set_viewport_position((left, above), False)
        if y - above < self.height:
            self.drop = int(bottom - above + 2)

    # Replacing

    def replacements(self):
        if self.options & REGEX:
            texts = []
            regions = self.find(self.to, texts)
        else:
            regions = self.matches
            texts = [self.to] * len(regions)
        if self.options & KEEP_CASE:
            texts = [keep_case(self.view.substr(r), t) for r, t in zip(regions, texts)]
        return list(zip(regions, texts))

    def edit(self, changes):
        if self.view.is_read_only():
            sublime.status_message("This view is read-only")
            return False
        self.run(changes)
        return True

    def replace_one(self):
        self.search()  # what the box shows may be a moment old
        i = self.current()
        if i < 0:
            return self.step(False)
        region, text = self.replacements()[i]
        if not self.edit([(region, text)]):
            return
        self.search()
        end = region.begin() + len(text)
        self.origin = end
        if region.empty() and text:  # or it would find the same place again
            end += 1
        if self.matches:
            return self.go(bisect_left(self.starts, end))
        self.select([self.origin])
        self.report()

    def replace_all(self):
        self.search()
        changes = self.replacements()
        if changes and self.edit(changes):
            sublime.status_message("Replaced %d match%s" % (len(changes), "" if len(changes) == 1 else "es"))
            self.search()
        self.report()

    # Find in selection

    def set_within(self):
        chosen = [r for r in self.view.sel() if not r.empty()]
        if not chosen or self.current() >= 0:  # typing has moved the selection
            chosen = [r for r in self.view.get_regions(_BEFORE) if not r.empty()] or chosen
        if not chosen:
            self.options &= ~WITHIN
            sublime.status_message("Select the text to search first")
            return
        self.origin = chosen[0].begin()
        self.view.add_regions(_WITHIN, chosen, "comment", "", sublime.DRAW_NO_FILL | sublime.NO_UNDO)

    def close(self):
        for key in (_MARKS, _WITHIN, _BEFORE):
            self.view.erase_regions(key)
        _open.pop(self.view.id(), None)


_job = None  # for the command: [(region, new text)], and what to select


def joined(view, changes):
    """Thousands of edits are slow, so then make fewer of them, with the text in between."""
    size = len(changes) // 1000
    if size < 2:
        return changes
    out = []
    for i in range(0, len(changes), size):
        part, texts = changes[i:i + size], []
        at = part[0][0].begin()
        for region, text in part:
            texts += [view.substr(sublime.Region(at, region.begin())), text]
            at = region.end()
        out.append((sublime.Region(part[0][0].begin(), at), "".join(texts)))
    return out


def apply(view, edit):
    if not _job:
        return
    changes, regions = _job
    carets = all(r.empty() for r in view.sel())
    for region, text in reversed(joined(view, changes)):
        view.replace(edit, region, text)
    if regions is None and changes and carets:  # they grew to what was put in there
        regions = [r.end() for r in view.sel()]
    if regions is not None:
        view.sel().clear()
        view.sel().add_all(regions)


def message(msg):
    head, query, to = msg.split("\n", 2)
    ident, what, options, width, height = head.split()
    view = sublime.View(int(ident))
    if not view.is_valid():
        return
    f = _open.get(view.id())
    if not f:
        if what == "close":
            return
        f = _open[view.id()] = Finder(view)
    old = f.query, f.options
    f.query, f.to, f.options, f.width, f.height = query, to, int(options), int(width), int(height)
    if what == "close":
        f.close()
    elif what == "focus":
        if view.window():
            view.window().focus_view(view)
    elif what == "open":
        f.origin = view.sel()[0].begin() if view.sel() else 0
        view.add_regions(_BEFORE, list(view.sel()), flags=sublime.HIDDEN | sublime.NO_UNDO)
        f.search()
        f.report()
    elif what == "within":
        f.set_within()
        f.search()
        f.from_origin()
    elif what == "type":
        f.later(f.from_origin)
    else:
        if old != (f.query, f.options) or f.took >= 0.03:
            f.search()  # a delayed search has not run yet
        if what == "select":
            if f.stale:
                f.search()
            if f.matches:
                f.select(f.matches)
            f.report()
        elif what == "one":
            f.replace_one()
        elif what == "all":
            f.replace_all()
        else:
            f.step(what == "previous")


def is_open(view):
    return view.id() in _open


def step(view, back):
    if is_open(view):
        _open[view.id()].step(back)


def show(view, how, text=""):
    """how: f to find, r to replace, c to close."""
    ipc.send("V %d %s\n%s" % (view.id(), how, text))


def modified(view):
    f = _open.get(view.id())
    if f and not f.moving:
        f.stale = True
        f.wanted += 1
        number = f.wanted

        def run():
            if number == f.wanted and is_open(view):
                f.search()
                f.report()
        sublime.set_timeout(run, 100 + int(min(f.took * 4, 0.4) * 1000))


def moved(view):
    f = _open.get(view.id())
    if f and not f.moving:
        sel = view.sel()
        if sel:
            f.origin = sel[0].begin()
        if not f.stale:  # else once it has searched again
            f.report()


def closed(view):
    _open.pop(view.id(), None)
