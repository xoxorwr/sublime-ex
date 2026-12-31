"""What a language server knows about names: references and renaming, in the References tab, and lists of symbols."""
import json
import os
import re
import tempfile

import sublime

from . import complete, ipc, language, lsp

SYMBOLS = {1: "File", 2: "Module", 3: "Namespace", 4: "Package", 5: "Class", 6: "Method", 7: "Property", 8: "Field", 9: "Constructor",
           10: "Enum", 11: "Interface", 12: "Function", 13: "Variable", 14: "Constant", 15: "String", 16: "Number", 17: "Boolean", 18: "Array",
           19: "Object", 20: "Key", 21: "Null", 22: "Enum member", 23: "Struct", 24: "Event", 25: "Operator", 26: "Type parameter"}
_renaming = {}  # by window: view, point


def _name_of(window, path):
    return next((os.path.relpath(path, f) for f in sorted(window.folders(), key=len, reverse=True) if path.startswith(f + os.sep)), path)


def _show(window, name, spots, rename=False, note=""):
    """In the References tab. spots: [(path, range)], or with the new text of its line and where the name is in it."""
    files = {}
    for path, where, *now in spots:
        files.setdefault(path, {})[where["start"]["line"], where["start"]["character"]] = where["end"]["character"], *now
    out = []
    for path in sorted(files):
        line_of, lines = language.lines_of(path), []
        for (line, start), (end, *now) in sorted(files[path].items()):
            if now:
                text, before, upto = now[0], now[0][:now[1]], now[0][:now[2]]
            else:
                text = line_of(line)
                before, upto = language.before(text, start), language.before(text, end)
            lines.append([line + 1, len(before) + 1, text, len(before.encode("utf-8")), len(upto.encode("utf-8"))])
        out.append([path, _name_of(window, path), lines])
    window.set_sidebar_visible(True)
    fd, path = tempfile.mkstemp(prefix="stmod-names-", dir=os.path.dirname(os.environ["STMOD_HOOK_SOCKET"]))
    with open(fd, "w", encoding="utf-8") as f:
        json.dump({"window": window.id(), "rename": int(rename), "name": name, "note": note, "files": out}, f, ensure_ascii=False)
    if not ipc.send("R " + path):
        os.unlink(path)


def _after(path, edits):
    """The spots of these edits once they are made."""
    line_of, lines = language.lines_of(path), {}
    for e in edits:
        lines.setdefault(e["range"]["start"]["line"], []).append(e)
    spots = []
    for line, here in lines.items():
        old, new, at, names = line_of(line), "", 0, []
        for e in sorted(here, key=lambda e: e["range"]["start"]["character"]):
            start, end = (len(language.before(old, e["range"][k]["character"])) for k in ("start", "end"))
            new += old[at:start]
            names.append((e["range"], len(new), len(new) + len(e["newText"])))
            new += e["newText"]
            at = end
        new += old[at:]
        spots += [(path, where, new, a, b) for where, a, b in names]
    return spots


def _defined(doc, run, view, point, done):
    """Where a name is defined. Servers that do not know all files can leave that out of the references."""
    def answered(result):
        found = [result] if isinstance(result, dict) else result or []
        done([(lsp.to_path(r.get("targetUri") or r["uri"]), r.get("targetSelectionRange") or r["range"]) for r in found])
    if run.can("definitionProvider"):
        run.server.ask("textDocument/definition", language.at_point(doc, view, point), answered)
    else:
        done([])


def references(window, view, point, stay, side_by_side=False):
    """stay: in the References tab, else in a list to choose from. Returns whether a server is asked."""
    doc, run = language.server_for(view, "referencesProvider")
    if not run:
        return False
    name = view.substr(view.word(point))

    def answered(result):
        spots = [(lsp.to_path(r["uri"]), r["range"]) for r in result or []]
        if not spots:
            window.status_message("No references to %s" % name)
        elif stay and window.folders():  # Sublime hides a side bar with nothing in it
            _defined(doc, run, view, point, lambda places: _show(window, name, spots + places))
        else:
            _defined(doc, run, view, point, lambda places: pick(spots + places))

    def pick(spots):
        found = sorted(language.places([{"uri": lsp.to_uri(path), "range": where} for path, where in spots]))
        here = view.file_name(), view.rowcol(point)[0] + 1
        language.go(window, view, found, side_by_side, next((i for i, p in enumerate(found) if p[:2] == here), 0))
    run.server.ask("textDocument/references", dict(language.at_point(doc, view, point), context={"includeDeclaration": True}), answered)
    return True


def rename(window, view, point):
    """Show what would change. The new name comes from the References tab: apply_rename."""
    doc, run = language.server_for(view, "renameProvider")
    if not run:
        return
    if not window.folders():
        window.status_message("Open a folder to rename")
        return
    word = view.substr(view.word(point))
    if not re.match(r"\w", word):
        window.status_message("There is no name here")
        return

    def show(spots, places):
        missed = next((p for p, where in places if not any(p == s and where["start"] == r["start"] for s, r in spots)), None)
        _show(window, word, spots, True, "The server leaves out the definition in %s" % os.path.basename(missed) if missed else "")

    def places(result):
        spots = [(path, e["range"]) for path, _, edits in language.edits_of(result or {}) for e in edits]
        if spots:
            _renaming[window.id()] = view, point
            _defined(doc, run, view, point, lambda places: show(spots, places))
        else:
            window.status_message("%s can't be renamed" % word)
    # Servers tell the places only with a new name.
    run.server.ask("textDocument/rename", dict(language.at_point(doc, view, point), newName=word + "_"), places)


def apply_rename(path):
    """From the hook: the new name, and the places to leave alone."""
    with open(path, encoding="utf-8") as f:
        what = json.load(f)
    os.unlink(path)
    window = next((w for w in sublime.windows() if w.id() == what["window"]), None)
    if not window or window.id() not in _renaming:
        return
    view, point = _renaming[window.id()]
    doc, run = language.server_for(view, "renameProvider")
    if not run:
        return
    without = {tuple(w) for w in what["without"]}

    def answered(result):
        changes, spots = [], []
        for path, version, edits in language.edits_of(result or {}):
            line_of = language.lines_of(path)
            place = lambda e: (path, e["range"]["start"]["line"] + 1, len(language.before(line_of(e["range"]["start"]["line"]), e["range"]["start"]["character"])) + 1)
            edits = [e for e in edits if place(e) not in without]
            if edits:
                spots += _after(path, edits)
                changes.append({"textDocument": {"uri": lsp.to_uri(path), "version": version}, "edits": edits})
        if not changes:
            ipc.send("I %d The server can't rename it to that" % window.id())
            return
        _renaming.pop(window.id(), None)
        language.apply(window, {"documentChanges": changes})
        _show(window, what["to"], spots, note="Renamed. Check and save %s." % ("the file" if len(changes) == 1 else "the files"))
    run.server.ask("textDocument/rename", dict(language.at_point(doc, view, point), newName=what["to"]), answered)


# Symbols

def _look(kind):
    name = SYMBOLS.get(kind, "")
    return next((k[:3] for k in complete.KINDS.values() if k[2] == name), sublime.KIND_AMBIGUOUS)


def file_symbols(window, view):
    doc, run = language.server_for(view, "documentSymbolProvider")
    if not run:
        return

    def answered(result):
        found = []

        def add(symbols, inside):
            for s in symbols:
                where = s.get("selectionRange") or s.get("range") or s["location"]["range"]
                found.append((where["start"], sublime.QuickPanelItem(
                    s["name"], annotation=(s.get("detail") or "").partition("\n")[0][:80] or s.get("containerName") or inside, kind=_look(s.get("kind")))))
                add(s.get("children") or [], s["name"])
        add(result or [], "")
        found.sort(key=lambda f: (f[0]["line"], f[0]["character"]))
        if not found:
            window.status_message("No symbols in this file")
            return
        start, scroll = [(r.a, r.b) for r in view.sel()], view.viewport_position()
        point = lambda i: view.text_point_utf16(found[i][0]["line"], found[i][0]["character"], clamp_column=True)

        def select(regions):
            view.sel().clear()
            view.sel().add_all([sublime.Region(a, b) for a, b in regions])

        def chosen(i):
            select(start)
            if i < 0:
                view.set_viewport_position(scroll, False)
                return
            view.run_command("add_jump_record", {"selection": start})
            select([(point(i), point(i))])
            view.show_at_center(point(i))

        def shown(i):
            if i >= 0:
                select([(point(i), point(i))])
                view.show_at_center(point(i))
        caret = start[0][1] if start else 0
        window.show_quick_panel([item for _, item in found], chosen, selected_index=max((i for i in range(len(found)) if point(i) <= caret), default=0), on_highlight=shown)
    run.server.ask("textDocument/documentSymbol", {"textDocument": {"uri": doc.uri}}, answered)


def project_symbols(window, view):
    doc, run = language.server_for(view, "workspaceSymbolProvider")
    if not run:
        return

    def ask(query):
        def answered(result):
            found = [(p, s) for s in result or [] for p in language.places(s["location"]) if "range" in s["location"]]
            if not found and not query:  # most want some text first
                window.show_input_panel("Symbol:", view.substr(view.word(view.sel()[0])).strip() if len(view.sel()) else "", ask, None, None)
                return
            if not found:
                window.status_message("No symbols with %s" % query)
                return
            items = [sublime.QuickPanelItem(s["name"], annotation="%s:%d" % (_name_of(window, p[0]), p[1]), kind=_look(s.get("kind"))) for p, s in found]
            language.choose(window, view, items, [p for p, _ in found])
        run.server.ask("workspace/symbol", {"query": query}, answered)
    ask("")
