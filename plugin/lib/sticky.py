"""Sticky scroll: tells the hook where the blocks of a view are. It draws the lines that open them."""
import os
import re
import tempfile

import sublime

from . import ipc, language, options

LARGE = 2000000  # characters
# Lines that say nothing about the block they are in, though they are at its edge.
IGNORED = re.compile(r"#\s*(if|ifdef|ifndef|elif|else|endif|define|undef|include|pragma|error|warning|line|region|endregion)\b|(public|private|protected|signals)\s*:$")

_sent = {}     # view: what the hook has
_soon = set()  # views to look at again
_rows = {}     # view: (change, tab size, answer of the server), blocks and starts of lines
_asked = {}    # view: the change that a server was asked about
_server = {}   # view: (change, blocks); None instead of them if it knows of none


def blocks(lines, tab):
    """[(row that opens it, row after it)] by indentation, for blocks of two lines and more."""
    found, stack = [], []  # stack: [row, indentation, whether something is inside]
    for row, line in enumerate(lines):
        text = line.strip()
        if not text or IGNORED.match(line if line[0] == "#" else text):
            continue
        lead = line[:len(line) - len(line.lstrip())]
        indent = len(lead.expandtabs(tab))
        last = None
        while stack and stack[-1][1] >= indent:
            last = stack.pop()
            if last[2] and row - last[0] > 1:
                found.append((last[0], row))
        start = row
        if last and last[1] == indent and (text in ("{", "(", "[", "begin") or text[0] == ")"):
            start = last[0]  # it goes on with what is above
            if found and found[-1] == (start, row):
                found.pop()
        if stack:
            stack[-1][2] = True
        stack.append([start, indent, False])
    found += [(start, len(lines)) for start, _, inside in stack if inside and len(lines) - start > 1]
    return sorted(found, key=lambda b: (b[0], -b[1]))


def _header(lines, row):
    """The row where the statement starts whose block opens on `row`."""
    text = lines[row].strip()
    if text == "{":
        indent, up = _indent(lines[row]), row - 1
        while up > max(0, row - 40) and (not lines[up].strip() or IGNORED.match(lines[up].strip()) or _indent(lines[up]) > indent):
            up -= 1
        if up < 0 or not lines[up].strip() or lines[up].rstrip()[-1] in ";{}":
            return row  # a block of its own
        row = up
    open_ = 0
    for up in range(row, max(-1, row - 40), -1):  # its parameters may be on more lines
        open_ += lines[up].count(")") - lines[up].count("(")
        if open_ <= 0:
            return up
    return row


def _indent(line):
    return len(line) - len(line.lstrip())


def from_server(lines, ranges):
    """The same as `blocks`, from the ranges that a language server says can be folded."""
    found = {}
    for r in ranges or []:
        start, end = r["startLine"], r["endLine"]
        if r.get("kind") in ("comment", "imports") or not 0 <= start < end < len(lines) or IGNORED.match(lines[start].strip()):
            continue
        if lines[end].strip()[:1] not in ("}", ")", "]"):
            end += 1
        start = _header(lines, start)
        if end - start > 1:
            found[start] = max(end, found.get(start, 0))
    return sorted(found.items())


def _wanted(view):
    return (options.get("sticky_scroll") and view.size() < LARGE
            and view.match_selector(0, "source, text.html, text.xml") and not view.match_selector(0, "text.find-in-files"))


def _ask(view):
    """Ask the server for the blocks. Until it answers the last ones stay."""
    doc, run = language.server_for(view, "foldingRangeProvider")
    change = view.change_count()
    if not run or _asked.get(view.id()) == change:
        return
    _asked[view.id()] = change

    def answered(ranges):
        if view.is_valid() and view.change_count() == change:
            _server[view.id()] = change, from_server(view.substr(sublime.Region(0, view.size())).split("\n"), ranges) or None
            changed(view, 0)
    run.server.ask("textDocument/foldingRange", {"textDocument": {"uri": doc.uri}}, answered)


def _places(view, known_blocks):
    """The blocks with where they are in the layout: [(y, end, row)]."""
    key = view.change_count(), view.settings().get("tab_size", 4), bool(known_blocks)
    known = _rows.get(view.id())
    if not known or known[0] != key:
        lines = view.substr(sublime.Region(0, view.size())).split("\n")
        starts, at = [], 0
        for line in lines:
            starts.append(at)
            at += len(line) + 1
        known = _rows[view.id()] = key, known_blocks or blocks(lines, key[1]), starts
    _, found, starts = known
    height, top = view.line_height(), view.text_to_layout(0)[1]
    y_of = lambda row: view.text_to_layout(starts[row])[1]
    if all(abs(y_of(row) - top - row * height) < 1 for row in {len(starts) * i // 8 for i in range(8)} | {len(starts) - 1}):
        y_of = lambda row: top + row * height  # nothing is wrapped or folded
    bottom = view.text_to_layout(view.size())[1] + height
    out = []
    for start, end in found:
        y, y_end = y_of(start), y_of(end) if end < len(starts) else bottom
        if y_end - y > height * 1.5:
            out.append((y, y_end, start))
    return out


def _show(view):
    if view.id() in _soon or not view.is_valid() or view.element() or view.settings().get("is_widget"):
        return
    known, theirs = _server.get(view.id()), None
    if _wanted(view) and language.server_for(view, "foldingRangeProvider")[1]:
        if known and known[0] == view.change_count():
            theirs = known[1]
        else:
            sublime.set_timeout(lambda: _ask(view))
            if known and known[1]:
                return
    now = view.change_count(), view.layout_extent()[1], view.line_height(), view.style().get("background") or "#1e1e1e", _wanted(view), bool(theirs)
    if _sent.get(view.id()) == now or (not now[4] and view.id() not in _sent):
        return
    out = _places(view, theirs) if now[4] else []
    left, top = view.viewport_position()
    width, height = view.viewport_extent()
    x, y = view.layout_to_window((left + width / 2, top + height / 2))
    red, green, blue = (now[3][i:i + 2] for i in (1, 3, 5))
    fd, path = tempfile.mkstemp(prefix="stmod-sticky-", dir=os.path.dirname(os.environ["STMOD_HOOK_SOCKET"]))
    with open(fd, "w") as f:
        f.write("%d %f %f %f ff%s%s%s\n" % (view.id(), x, y, now[2], blue, green, red))
        f.writelines("%f %f %d\n" % b for b in out)
    if ipc.send("O " + path):
        _sent[view.id()] = now
    else:
        os.unlink(path)


def changed(view, wait=150):
    """Look at it again, once nothing changed for a moment."""
    if view.id() in _soon or view.element() or view.settings().get("is_widget") or "STMOD_HOOK_SOCKET" not in os.environ:
        return
    _soon.add(view.id())

    def look():
        _soon.discard(view.id())
        _show(view)
    sublime.set_timeout_async(look, wait)


def show_all(window):
    """The views that are on the screen."""
    for group in range(window.num_groups() if window else 0):
        for sheet in window.selected_sheets_in_group(group):
            if sheet.view():
                changed(sheet.view(), 30)


def _room(view, lines):
    """Sublime keeps lines free around the caret; as many as cover the text now, if the user does not want more."""
    settings = view.settings()
    settings.erase("scroll_context_lines")
    if lines > settings.get("scroll_context_lines", 0):
        settings.set("scroll_context_lines", lines)


def message(what, ident, value=0):
    view = sublime.View(ident)
    if not view.is_valid():
        return
    if what == "moved":
        changed(view, 30)
    elif what == "lost":
        _sent.pop(ident, None)
    elif what == "room":
        _room(view, value)
    elif what == "go":
        line = view.line(view.text_point(value, 0))
        text = view.substr(line)
        at = line.a + len(text) - len(text.lstrip())
        view.sel().clear()
        view.sel().add(at)
        view.show(at)


def ready(view):
    """A server can be asked now."""
    for known in (_asked, _server):
        known.pop(view.id(), None)
    changed(view, 30)


def closed(view):
    for known in (_sent, _rows, _asked, _server):
        known.pop(view.id(), None)
    _soon.discard(view.id())


def start():
    def show():
        lines = options.get("sticky_scroll_lines", 5)
        ipc.send("O %d" % max(1, lines if isinstance(lines, int) else 5))
        for window in sublime.windows():
            show_all(window)
    options.on_change("sticky", show)
    show()


def stop():
    for window in sublime.windows():
        for view in window.views():
            view.settings().erase("scroll_context_lines")
