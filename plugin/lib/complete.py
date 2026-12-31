"""Completions of language servers in Sublime's own list, and what is shown below it about the chosen one."""
import json
import os
import re

import sublime

from . import code, ipc, language, options, parameters

KINDS = {  # LSP's number: Sublime's look, and the kinds of symbols it may be
    2: (sublime.KIND_ID_FUNCTION, "m", "Method", (6, 9, 12)), 3: (sublime.KIND_ID_FUNCTION, "f", "Function", (12, 6)), 4: (sublime.KIND_ID_FUNCTION, "c", "Constructor", (9, 6, 23, 5)),
    5: (sublime.KIND_ID_VARIABLE, "f", "Field", (8, 7, 13)), 6: (sublime.KIND_ID_VARIABLE, "v", "Variable", (13, 14)), 7: (sublime.KIND_ID_TYPE, "c", "Class", (5, 23)),
    8: (sublime.KIND_ID_TYPE, "i", "Interface", (11,)), 9: (sublime.KIND_ID_NAMESPACE, "m", "Module", ()), 10: (sublime.KIND_ID_VARIABLE, "p", "Property", (7, 8)),
    11: (sublime.KIND_ID_VARIABLE, "u", "Unit", ()), 12: (sublime.KIND_ID_VARIABLE, "v", "Value", (14,)), 13: (sublime.KIND_ID_TYPE, "e", "Enum", (10,)),
    14: (sublime.KIND_ID_KEYWORD, "k", "Keyword", ()), 15: (sublime.KIND_ID_SNIPPET, "s", "Snippet", ()), 17: (sublime.KIND_ID_NAVIGATION, "f", "File", ()),
    19: (sublime.KIND_ID_NAVIGATION, "d", "Folder", ()), 20: (sublime.KIND_ID_VARIABLE, "e", "Enum member", (22,)), 21: (sublime.KIND_ID_VARIABLE, "c", "Constant", (14, 13)),
    22: (sublime.KIND_ID_TYPE, "s", "Struct", (23, 5)), 23: (sublime.KIND_ID_VARIABLE, "e", "Event", ()), 24: (sublime.KIND_ID_KEYWORD, "o", "Operator", ()),
    25: (sublime.KIND_ID_TYPE, "t", "Type parameter", ()),
}
WIDTH = 88  # columns of a text


class _Item:
    def __init__(self, run, view, item, name, start, end, at):
        self.run, self.view, self.item, self.name = run, view, item, name
        self.start, self.end, self.at = start, end, at  # what it replaces, and where the caret was
        self.resolved = not (isinstance(run.can("completionProvider"), dict) and run.can("completionProvider").get("resolveProvider"))
        self.waiting = []  # to be told once it is resolved
        self.more = 0      # others of the same name
        self.place = None  # where its source is


_items = {}   # number: _Item, of the last two lists
_count = 0
_asked = None  # the running request: (CompletionList, [(server, number)])
_shown = -1    # the number that the hook asked about
_details = None  # whether the code is shown too; as it was left last time


def triggers(view, run):
    """Let Sublime's list open by itself after the characters that the server names."""
    chars = "".join(c for c in (run.can("completionProvider") or {}).get("triggerCharacters") or [] if not c.isspace() and not c.isalnum())
    settings = view.settings()
    if not options.get("lsp_completion"):
        chars = ""
    mine = {"characters": chars, "selector": "- comment - string", "stmod": True}
    old = [t for t in settings.get("auto_complete_triggers") or [] if not t.get("stmod")]
    new = old + [mine] if chars else old
    if new != (settings.get("auto_complete_triggers") or []):
        settings.set("auto_complete_triggers", new)


def refresh():
    """After a change of the settings."""
    for window in sublime.windows():
        for view in window.views():
            run = language.server_for(view, "completionProvider")[1]
            if run:
                triggers(view, run)


def _fill(answer, items, item):
    """A list may say once what is the same for all of its items."""
    same = answer.get("itemDefaults") or {} if isinstance(answer, dict) else {}
    for key in ("insertTextFormat", "data"):
        if key in same:
            item.setdefault(key, same[key])
    if "editRange" in same and "textEdit" not in item:
        text = item.get("textEditText", item["label"])
        span = same["editRange"]
        item["textEdit"] = dict({"newText": text}, **(span if "insert" in span else {"range": span}))
    return item


def query(view, prefix, locations):
    """The list for Sublime, filled in when the servers have answered; None without a server."""
    global _asked
    doc = language.doc_of(view) if options.get("lsp_completion") else None
    servers = [r for r in doc.servers if r.server.ready and r.can("completionProvider")] if doc else []
    if not servers:
        return None
    if _asked:
        for run, number in _asked[1]:
            run.server.cancel(number)
        _asked[0].set_completions([])
    at = locations[0]
    out, asks, answers = sublime.CompletionList(), [], []
    _asked = out, asks
    before = view.substr(at - 1) if at else ""

    def answered(run, answer):
        global _asked
        answers.append((run, answer))
        if len(answers) == len(servers):
            _asked = None
            _set(out, view, prefix, at, answers)
    for run in servers:
        typed = not prefix and before in ((run.can("completionProvider") or {}).get("triggerCharacters") or [])
        context = {"triggerKind": 2, "triggerCharacter": before} if typed else {"triggerKind": 1}
        asks.append((run, run.server.ask("textDocument/completion", dict(language.at_point(doc, view, at), context=context),
                                         lambda answer, run=run: answered(run, answer))))
    return out


def _short(text, most):
    return text if len(text) <= most else text[:most - 1] + "…"


def _set(out, view, prefix, at, answers):
    global _count
    for number in [n for n in _items if n < _count - 4000]:
        del _items[number]
    found, incomplete, names = [], False, {}
    for run, answer in answers:
        items = answer.get("items", []) if isinstance(answer, dict) else answer or []
        incomplete = incomplete or isinstance(answer, dict) and answer.get("isIncomplete", False)
        for item in sorted(items, key=lambda i: i.get("sortText") or i["label"]):
            item = _fill(answer, items, item)
            edit = item.get("textEdit")
            span = edit and (edit.get("insert") or edit.get("range"))
            start, end = (view.text_point_utf16(p["line"], p["character"]) for p in (span["start"], span["end"])) if span else (at - len(prefix), at)
            label = item["label"].strip().lstrip("•").strip()
            name = (re.match(r"[~@#$]?\w[\w!?]*", label) or re.match(r".*", label)).group()
            deprecated = item.get("deprecated") or 1 in (item.get("tags") or [])
            more = item.get("labelDetails") or {}
            beside, detail = more.get("detail") or "", (item.get("detail") or "").partition("\n")[0]
            note = "deprecated" if deprecated else more.get("description") or ("" if detail == beside else detail)
            _count += 1
            one = _items[_count] = _Item(run, view, item, name, start, end, at)
            names.setdefault(name, []).append(one)
            look = KINDS.get(item.get("kind"))
            # Sublime looks for what is typed in the trigger.
            trigger = item.get("filterText", "").strip() if name not in label else label
            if trigger == label:  # labelDetails: `detail` goes right after the label, `description` to the right edge
                trigger += _short(beside, 70)
            found.append(sublime.CompletionItem.command_completion(
                trigger or label, "stmod_complete", {"id": _count}, _short(note, 60),
                look[:3] if look else sublime.KIND_AMBIGUOUS))
            found[-1].flags = sublime.COMPLETION_FLAG_KEEP_PREFIX
    for same in names.values():
        for one in same:
            one.more = len(same) - 1
    flags = sublime.INHIBIT_WORD_COMPLETIONS if found else 0
    before = view.substr(at - len(prefix) - 1) if at > len(prefix) else ""
    if found and any(before in (run.can("completionProvider") or {}).get("triggerCharacters", []) for run, _ in answers):
        flags |= sublime.INHIBIT_EXPLICIT_COMPLETIONS  # a part of something: no snippets
    if incomplete:
        flags |= sublime.DYNAMIC_COMPLETIONS
    out.set_completions(found, flags)


def _resolve(one, done):
    if one.resolved:
        done()
        return
    one.waiting.append(done)
    if len(one.waiting) > 1:
        return

    def answered(item):
        one.resolved = True
        if item:
            one.item.update({k: v for k, v in item.items() if v is not None})
        waiting, one.waiting = one.waiting, []
        for tell in waiting:
            tell()
    one.run.server.ask("completionItem/resolve", one.item, answered)


# Inserting

def _snippet(text):
    """Sublime has no choices in snippets: take the first one."""
    return re.sub(r"\$\{(\d+)\|((?:\\.|[^,|\\])*)(?:,(?:\\.|[^|\\])*)?\|\}", r"${\1:\2}", text)


def insert(view, token, ident):
    one = _items.get(ident)
    if not one:
        return
    item = one.item
    text = (item.get("textEdit") or {}).get("newText") or item.get("insertText") or item["label"]
    if item.get("insertTextFormat") == 2:
        text = _snippet(text)
    else:
        text = text.replace("\\", "\\\\").replace("$", "\\$").replace("}", "\\}")
    typed = view.sel()[0].b - one.at
    had = one.resolved
    if had:
        language.edit(view, token, item.get("additionalTextEdits") or [])
    for caret in reversed(list(view.sel())):
        start = caret.begin() - max(0, one.at - one.start + typed)
        # Another caret may have something else before it.
        if view.substr(sublime.Region(start, caret.begin())) != view.substr(sublime.Region(view.sel()[0].begin() - (caret.begin() - start), view.sel()[0].begin())):
            start = view.word(caret.begin()).begin() if caret.begin() > view.word(caret.begin()).begin() else caret.begin()
        view.erase(token, sublime.Region(start, caret.end() + max(0, one.end - one.at)))
    view.run_command("insert_snippet", {"contents": text})
    if "(" in text:
        parameters.completed(view)

    def rest():
        if not had and item.get("additionalTextEdits"):
            view.run_command("stmod_edits", {"edits": item["additionalTextEdits"]})
        command = (item.get("command") or {}).get("command")
        if command == "editor.action.triggerSuggest":
            view.run_command("auto_complete", {"disable_auto_insert": True})
        elif command and not command.startswith("editor.action."):
            one.run.server.ask("workspace/executeCommand", {"command": command, "arguments": item["command"].get("arguments", [])}, lambda _: None)
    _resolve(one, rest)


# The panel

def _tell(ident, lines, foot="", note=""):
    ipc.send("A " + json.dumps({"id": ident, "lines": lines, "foot": foot, "note": note}, separators=(",", ":")))


def chosen(ident):
    """From the hook: this one is chosen in the list. Tell what it is."""
    global _shown
    _shown = ident
    one = _items.get(ident)
    if one:
        _resolve(one, lambda: ident == _shown and _find_source(one, lambda place: ident == _shown and _show(ident, one, place)))


def _kept():
    return os.path.join(sublime.cache_path(), "stmod-details")


def details():
    global _details
    if _details is None:
        _details = os.path.exists(_kept())
    return _details


def toggle_details():
    global _details
    _details = not details()
    if _details:
        open(_kept(), "w").close()
    elif os.path.exists(_kept()):
        os.unlink(_kept())
    chosen(_shown)


def is_ours(view):
    """Whether the chosen one in the list is from a server."""
    return view.is_auto_complete_visible() and _shown in _items


def _find_source(one, done):
    """Where the code of an entry is. Servers do not say, so look for its name; if several have it, there is no telling."""
    kinds = KINDS.get(one.item.get("kind"), (0, 0, 0, ()))[3]
    if one.place or not kinds or not one.run.can("workspaceSymbolProvider"):
        done(one.place)
        return

    def answered(result):
        item = one.item
        about = " ".join(str(t) for t in (item.get("detail"), (item.get("labelDetails") or {}).get("description"), (item.get("labelDetails") or {}).get("detail"),
                                          item["label"], json.dumps(item.get("documentation") or "")) if t)
        found = [s for s in result or [] if re.split(r"[.:(]+", s["name"].rstrip("()"))[-1] == one.name]
        found = [s for s in found if s.get("kind") in kinds] or found  # some servers are careless with it
        inside = [s for s in found if s.get("containerName") and re.search(r"\b%s\b" % re.escape(re.split(r"\W+", s["containerName"].strip())[-1]), about)]
        spots = {p: s for s in inside or found for p in language.places(s["location"])}
        signature = "".join(((item.get("labelDetails") or {}).get("detail") or "").split())
        if len(spots) > 1 and signature:  # overloads
            code_at = lambda p: "".join("".join(language.text_of(p[0]).split("\n")[p[1] - 1:p[1] + 9])[p[2] - 1:].split())
            spots = {p: s for p, s in spots.items() if code_at(p).startswith(one.name + signature)}
        one.place = next(iter(spots)) if len(spots) == 1 else None
        done(one.place)
    one.run.server.ask("workspace/symbol", {"query": one.name}, answered)


def _show(ident, one, place):
    view, item, lines = one.view, one.item, []
    text = None
    if place:
        text = language.text_of(place[0]).expandtabs(view.settings().get("tab_size", 4)).split("\n")
        if place[1] > len(text):
            text = None
        elif details():
            lines = code.runs(view, code.source(text, place[1] - 1)[0], language.syntax_of(view, place[0]))
    if not details():
        said = code.summary(item.get("documentation")) or (code.summary("\n".join(code.short(text, place[1] - 1)[0])) if text else "")
        width = min(WIDTH, max(30, int(view.viewport_extent()[0] / view.em_width()) - 4))
        lines = [[[said if len(said) <= width else said[:width - 1].rstrip() + "…", None, 0]]] if said else []
        place = None
    elif not lines:
        place = None
        detail, more = item.get("detail") or "", (item.get("labelDetails") or {}).get("detail") or ""
        given = item.get("documentation") or ""
        if re.search(r"\b%s\s*(\(|:)" % re.escape(one.name), given if isinstance(given, str) else given.get("value", "")):
            detail = ""  # it is in there
        elif detail and one.name not in detail:
            detail = one.name + detail if more and detail.startswith(more) else "%s %s%s" % (detail, one.name, more) if more.startswith("(") else ""
        width = min(WIDTH, max(30, int(view.viewport_extent()[0] / view.em_width()) - 4))
        documentation = code.lines(view, given, width)
        lines = (code.wrap(code.runs(view, detail), width) if detail else []) + ([[]] if detail and documentation else []) + documentation
    adds = [e["newText"].strip().partition("\n")[0] for e in item.get("additionalTextEdits") or [] if e["newText"].strip()]
    notes = ["Deprecated"] if item.get("deprecated") or 1 in (item.get("tags") or []) else []
    notes += ["%d more overload%s" % (one.more, "" if one.more == 1 else "s")] if one.more and item.get("kind") in (2, 3, 4) else []
    notes += ["Adds: " + adds[0]] if adds else []
    if notes and not lines:
        lines = code.runs(view, one.item["label"].strip())
    _tell(ident, lines, "%s:%d" % (os.path.basename(place[0]), place[1]) if place else "", ", ".join(notes))


def go(ident):
    """From the hook: a click on the place."""
    one = _items.get(ident)
    if one and one.place:
        one.view.run_command("hide_auto_complete")
        language.go(one.view.window(), one.view, [one.place])
