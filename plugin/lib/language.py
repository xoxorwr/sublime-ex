"""Language servers: which ones run, the files they know, and what they say about them."""
import json
import os
import shutil
import tempfile
import time

import sublime

from . import ipc, lsp, runner

SETTINGS = "sublime-ex.sublime-settings"
IDS = {"c++": "cpp", "objc": "objective-c", "objc++": "objective-cpp", "js": "javascript", "ts": "typescript", "shell.bash": "shellscript"}
_lsp_package = None  # whether that package is used, once known
_running = {}  # (name, root): _Running
_docs = {}     # buffer: _Doc
_failed = {}   # (name, root): why it does not run
_ends = {}     # (name, root): when it stopped by itself
_told = {}     # window: the notes that it has
on_ready = lambda view, run: None  # a server can be asked about this view now
_configs = {}  # window: (when, settings of its servers)


class _Doc:
    """A file that servers know."""

    def __init__(self, view, servers):
        self.view, self.path, self.servers = view, view.file_name(), servers
        self.scope, self.uri = view.scope_name(0).split()[0], lsp.to_uri(view.file_name())
        self.version, self.edited = 0, 0
        self.clones = {view.id()}

    def text(self):
        return self.view.substr(sublime.Region(0, self.view.size()))


class _Running:
    def __init__(self, name, root, config):
        self.name, self.root, self.config = name, root, config
        self.found, self.due = {}, set()  # path: its problems; those not shown yet
        self.server = None

    def can(self, what):
        """What it says about `definitionProvider` or such, None if it can't."""
        value = self.server.can.get(what)
        return None if value is None or value is False else value


# Settings

def _merge(old, new):
    out = dict(old)
    for key, value in (new or {}).items():
        out[key] = _merge(old[key], value) if isinstance(value, dict) and isinstance(old.get(key), dict) else value
    return out


def has_lsp_package():
    """Whether the LSP package is installed and not disabled. As it was at the start: updates disable packages for a moment."""
    global _lsp_package
    if _lsp_package is None:
        there = os.path.isfile(os.path.join(sublime.installed_packages_path(), "LSP.sublime-package")) or os.path.isfile(os.path.join(sublime.packages_path(), "LSP", "boot.py"))
        _lsp_package = there and "LSP" not in (sublime.load_settings("Preferences.sublime-settings").get("ignored_packages") or [])
    return _lsp_package


def configs(window):
    """The servers of a window: ours, with what the settings and the project file change."""
    if has_lsp_package():
        return {}  # or there would be two of everything
    known = _configs.get(window.id())
    if known and time.time() - known[0] < 2:
        return known[1]
    ours = sublime.decode_value(sublime.load_resource("Packages/%s/%s" % (__package__.split(".")[0], SETTINGS)))["lsp"]
    user = sublime.load_settings(SETTINGS).get("lsp")
    out = _merge(ours, user if isinstance(user, dict) else {})
    path = runner.project_file(window)
    if path and os.path.isfile(path):
        try:
            with open(path, encoding="utf-8") as f:
                mine = (sublime.decode_value(f.read()) or {}).get("lsp")
            out = _merge(out, mine if isinstance(mine, dict) else {})
        except (OSError, ValueError, AttributeError):
            pass  # the Run tab says so
    out = {name: _merge(c, c.get(sublime.platform())) for name, c in out.items() if isinstance(c, dict)}
    _configs[window.id()] = time.time(), out
    return out


def settings_changed():
    """Start again what is set up differently now."""
    _configs.clear()
    _failed.clear()
    _ends.clear()
    for key, run in list(_running.items()):
        docs = [d for d in _docs.values() if run in d.servers]
        window = docs and docs[0].view.window()
        if not window or configs(window).get(run.name) != run.config:
            _stop(key)
    for window in sublime.windows():
        attach_window(window)


# Starting and stopping

def _root(window, name, path):
    """The folder that a server of this file works in."""
    inside = [f for f in window.folders() if path.startswith(f + os.sep)]
    if inside:
        return max(inside, key=len)
    for (n, root) in _running:  # a header of the system, say
        if n == name and root in window.folders():
            return root
    return os.path.dirname(path)


def _hello(root, config, window):
    folders = [f for f in window.folders()] or [root]
    if root not in folders:
        folders = [root]
    text = {"documentationFormat": ["markdown", "plaintext"]}
    return {
        "processId": os.getpid(), "clientInfo": {"name": "sublime-ex"}, "rootUri": lsp.to_uri(root), "rootPath": root,
        "workspaceFolders": [{"uri": lsp.to_uri(f), "name": os.path.basename(f)} for f in folders],
        "initializationOptions": config.get("initialization_options", {}),
        "capabilities": {
            "general": {"positionEncodings": ["utf-16"]},
            "window": {"workDoneProgress": False, "showMessage": {}},
            "workspace": {"configuration": True, "workspaceFolders": True, "applyEdit": True, "didChangeConfiguration": {},
                          "symbol": {}, "executeCommand": {}, "workspaceEdit": {"documentChanges": True}},
            "textDocument": {
                "synchronization": {"didSave": True},
                "publishDiagnostics": {"relatedInformation": True, "versionSupport": True},
                "foldingRange": {}, "definition": {"linkSupport": True}, "typeDefinition": {"linkSupport": True}, "declaration": {"linkSupport": True},
                "implementation": {"linkSupport": True}, "references": {}, "documentSymbol": {"hierarchicalDocumentSymbolSupport": True},
                "hover": {"contentFormat": ["markdown", "plaintext"]}, "rename": {"prepareSupport": True}, "formatting": {},
                "codeAction": {"codeActionLiteralSupport": {"codeActionKind": {"valueSet": ["quickfix"]}}, "dataSupport": True,
                               "resolveSupport": {"properties": ["edit"]}},
                "completion": {"contextSupport": True, "completionItem": dict(
                    text, snippetSupport=True, deprecatedSupport=True, tagSupport={"valueSet": [1]}, insertReplaceSupport=True,
                    labelDetailsSupport=True, resolveSupport={"properties": ["documentation", "detail", "additionalTextEdits"]}),
                    "completionItemKind": {"valueSet": list(range(1, 26))}, "completionList": {"itemDefaults": ["editRange", "insertTextFormat", "data"]}},
                "signatureHelp": {"contextSupport": True, "signatureInformation": dict(
                    text, activeParameterSupport=True, parameterInformation={"labelOffsetSupport": True})},
            },
        },
    }


def _start(window, name, root, config):
    """The server for a folder, None if it does not run."""
    key = name, root
    if key in _running:
        return _running[key]
    if key in _failed:
        return None
    argv = [os.path.expanduser(sublime.expand_variables(a, window.extract_variables())) for a in config.get("cmd") or []]
    path = shutil.which(argv[0]) if argv else None
    if not path:
        _failed[key] = "%s is not installed" % argv[0] if argv else 'it has no "cmd"'
        return None
    run = _Running(name, root, config)

    def ready():
        if config.get("settings"):
            run.server.tell("workspace/didChangeConfiguration", {"settings": config["settings"]})
        for doc in _docs.values():
            if run in doc.servers:
                for clone in doc.clones:
                    on_ready(sublime.View(clone), run)

    def ended(log):
        _running.pop(key, None)
        print("%s stopped:" % argv[0], *log, sep="\n  ")
        for ident, doc in list(_docs.items()):
            doc.servers = [r for r in doc.servers if r is not run]
            if not doc.servers:
                _drop(ident)
        run.found = {}
        _show(run, "")
        now = time.time()
        _ends[key] = [t for t in _ends.get(key, []) if now - t < 180] + [now]
        if len(_ends[key]) < 4:
            for w in sublime.windows():
                attach_window(w)
        else:
            _failed[key] = "%s keeps stopping" % os.path.basename(argv[0])
            notes()

    try:
        run.server = lsp.Server([path] + argv[1:], root, config.get("env", {}), _hello(root, config, window), ready,
                                lambda method, params: _asked(run, method, params), lambda method, params: _heard(run, method, params), ended)
    except OSError as e:
        _failed[key] = "%s does not start: %s" % (argv[0], e.strerror)
        return None
    _running[key] = run
    return run


def _stop(key):
    run = _running.pop(key)
    run.server.stop()
    run.found = {}
    _show(run, "")
    for ident, doc in list(_docs.items()):
        if run in doc.servers:
            doc.servers.remove(run)
            if not doc.servers:
                _drop(ident)


def stop_all():
    for key in list(_running):
        _stop(key)


def restart(window):
    """The ones of this window, also those that failed."""
    for key, run in list(_running.items()):
        if run.root in window.folders() or any(run in d.servers and d.view.window() == window for d in _docs.values()):
            _stop(key)
    _configs.clear()
    _failed.clear()
    _ends.clear()
    attach_window(window)


def _unused():
    """Stop those without a file; not at once, as another one may be opened."""
    for key, run in list(_running.items()):
        if not any(run in d.servers for d in _docs.values()) and not any(run.root in w.folders() for w in sublime.windows()):
            _stop(key)


def notes():
    """Tell each window what is wrong with the servers of its open files."""
    for window in sublime.windows():
        found = []
        for view in window.views():
            path = view.file_name()
            for name, config in configs(window).items() if path else ():
                if config.get("enabled", True) and view.match_selector(0, config.get("selector", "")):
                    why = _failed.get((name, _root(window, name, path)))
                    syntax = view.syntax()
                    text = why and "%s, so there is no help with %s." % (why, syntax.name if syntax else name)
                    if text and text not in found:
                        found.append(text)
        if found != _told.get(window.id(), []) and _to_hook("N", {"window": window.id(), "notes": found}):
            _told[window.id()] = found


# Files

def attach(view):
    """Tell the servers of a file that it is open."""
    path, window = view.file_name(), view.window()
    if not path or not window or view.is_loading() or view.settings().get("is_widget") or view.element():
        return
    doc = _docs.get(view.buffer_id())
    if doc and doc.path == path and doc.scope == view.scope_name(0).split()[0]:
        doc.clones.add(view.id())
        hover_wanted(view)
        for run in doc.servers:
            if run.server.ready:
                on_ready(view, run)
        return
    if doc:
        _forget(view.buffer_id())
    servers = []
    for name, config in configs(window).items():
        if config.get("enabled", True) and view.match_selector(0, config.get("selector", "")):
            run = _start(window, name, _root(window, name, path), config)
            servers += [run] if run else []
    notes()
    if not servers:
        return
    doc = _docs[view.buffer_id()] = _Doc(view, servers)
    hover_wanted(view)
    kind = doc.scope.partition(".")[2]
    for run in servers:
        if run.server.ready:
            on_ready(view, run)
        run.server.tell("textDocument/didOpen", {"textDocument": {"uri": doc.uri, "languageId": IDS.get(kind, kind), "version": 0, "text": doc.text()}})


def attach_window(window):
    for group in range(window.num_groups()):
        view = window.active_view_in_group(group)
        if view:
            attach(view)


def hover_wanted(view):
    """What the user set. Then it is off for the view itself, or Sublime's own popup shows too."""
    settings = view.settings()
    settings.erase("show_definitions")
    wanted = settings.get("show_definitions", True)
    settings.set("show_definitions", False)
    return wanted


def _drop(ident):
    """No server knows it any more."""
    doc = _docs.pop(ident)
    for clone in doc.clones:
        for name in ("show_definitions", "auto_complete_triggers"):
            sublime.View(clone).settings().erase(name)
    return doc


def _forget(ident):
    doc = _drop(ident)
    for run in doc.servers:
        run.server.tell("textDocument/didClose", {"textDocument": {"uri": doc.uri}})


def closed(view):
    for ident, doc in list(_docs.items()):
        if view.id() not in doc.clones:
            continue
        doc.clones.discard(view.id())
        if doc.clones:
            doc.view = sublime.View(next(iter(doc.clones)))
        else:
            _forget(ident)
            sublime.set_timeout(_unused, 20000)
            sublime.set_timeout(notes, 100)


def changed(buffer, changes):
    """changes: None if all of the text is new."""
    doc = _docs.get(buffer.id())
    if not doc:
        return
    doc.version += 1
    doc.edited = time.time()
    parts = [{"range": {"start": {"line": c.a.row, "character": c.a.col_utf16}, "end": {"line": c.b.row, "character": c.b.col_utf16}},
              "rangeLength": c.len_utf16, "text": c.str} for c in changes or []]
    for run in doc.servers:
        kind = run.can("textDocumentSync")
        kind = kind.get("change", 0) if isinstance(kind, dict) else kind
        if run.server.ready and not kind:
            continue
        whole = [{"text": doc.text()}]  # also before we know which it wants
        run.server.tell("textDocument/didChange", {"textDocument": {"uri": doc.uri, "version": doc.version},
                                                   "contentChanges": parts if parts and kind == 2 else whole})


def saved(view):
    path = view.file_name()
    if path.endswith(".sublime-project") or os.path.basename(path) == SETTINGS:
        sublime.set_timeout(settings_changed, 300)  # once Sublime has read it
    attach(view)
    doc = _docs.get(view.buffer_id())
    for run in doc.servers if doc else ():
        sync = run.can("textDocumentSync")
        save = sync.get("save") if isinstance(sync, dict) else sync
        if save:
            with_text = isinstance(save, dict) and save.get("includeText")
            run.server.tell("textDocument/didSave", dict({"textDocument": {"uri": doc.uri}}, **({"text": doc.text()} if with_text else {})))


# What servers say

def _asked(run, method, params):
    if method == "workspace/configuration":
        def section(name):
            value = run.config.get("settings", {})
            for part in name.split(".") if name else ():
                value = value.get(part) if isinstance(value, dict) else None
            return value
        return [section(i.get("section")) for i in params.get("items", [])]
    if method == "workspace/workspaceFolders":
        return [{"uri": lsp.to_uri(run.root), "name": os.path.basename(run.root)}]
    if method in ("client/registerCapability", "client/unregisterCapability"):
        for one in params.get("registrations", []):
            what = one["method"].partition("/")[2]
            run.server.can.setdefault(what + "Provider", one.get("registerOptions") or True)
        return None
    if method in ("window/workDoneProgress/create", "window/showMessageRequest", "workspace/semanticTokens/refresh",
                  "workspace/inlayHint/refresh", "workspace/codeLens/refresh", "workspace/diagnostic/refresh"):
        return None
    if method == "workspace/applyEdit":
        window = next(iter(_windows(run)), sublime.active_window())
        apply(window, params["edit"])
        return {"applied": True}
    raise NotImplementedError


def _heard(run, method, params):
    if method == "textDocument/publishDiagnostics":
        path = lsp.to_path(params["uri"])
        doc = next((d for d in _docs.values() if d.path == path), None)
        if path and not (doc and params.get("version") is not None and params["version"] < doc.version):  # newer ones will come
            run.found[path] = params.get("diagnostics") or []
            run.due.add(path)
            _show_soon(run, path)
    elif method == "window/showMessage" and params.get("type") == 1:
        sublime.status_message("%s: %s" % (run.name, params.get("message", "").partition("\n")[0]))


def doc_of(view):
    return _docs.get(view.buffer_id())


def just_typed(view):
    """Whether the text was changed a moment ago, not only the caret moved."""
    doc = _docs.get(view.buffer_id())
    return bool(doc) and time.time() - doc.edited < 0.3


def _to_hook(kind, data):
    folder = os.path.dirname(os.environ.get("STMOD_HOOK_SOCKET", ""))
    if not folder:
        return False
    fd, path = tempfile.mkstemp(prefix="stmod-lsp-", dir=folder)
    with open(fd, "w", encoding="utf-8") as f:
        json.dump(data, f)
    if ipc.send("B %s %s" % (kind, path)):
        return True
    os.unlink(path)
    return False


def _show_soon(run, path):
    """Errors in what is only half written are of no use: wait until the typing stops."""
    doc = next((d for d in _docs.values() if d.path == path), None)
    wait = 0.4 - (time.time() - doc.edited) if doc else 0
    if wait > 0:
        sublime.set_timeout(lambda: _show_soon(run, path), int(wait * 1000) + 10)
    elif path in run.due:
        run.due.discard(path)
        _show(run, path)


def lines_of(path):
    """A function for the text of a line of a file, as it is now."""
    doc = next((d for d in _docs.values() if d.path == path), None)
    if doc:
        return lambda n: doc.view.substr(doc.view.line(doc.view.text_point(n, 0)))
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            lines = f.read().split("\n")
    except OSError:
        lines = []
    return lambda n: lines[n] if n < len(lines) else ""


def before(line, units):
    """The start of a line, that many UTF-16 units long."""
    return line.encode("utf-16-le", "surrogatepass")[:units * 2].decode("utf-16-le", "ignore")


def _windows(run):
    docs = {d.view.window().id() for d in _docs.values() if run in d.servers and d.view.window()}
    return [w for w in sublime.windows() if w.id() in docs or run.root in w.folders()]


def _show(run, path):
    """The problems of a file; path: "" when the server is gone."""
    found = []
    if path:
        line_of = lines_of(path)
        place = lambda at, line: (at["line"] + 1, len(before(line(at["line"]), at["character"]).encode("utf-8")) + 1)  # columns are bytes
        order = lambda d: (d["range"]["start"]["line"], d["range"]["start"]["character"])
        for d in sorted(run.found.get(path, []), key=order):
            if d.get("severity", 1) > 2:
                continue
            message = d["message"] if isinstance(d["message"], str) else d["message"].get("value", "")
            text, *more = [l.strip() for l in message.split("\n") if l.strip()] or ["?"]
            found.append([*place(d["range"]["start"], line_of), d.get("severity", 1) - 1, text, path])
            found += [[0, 0, 2, l, path] for l in more]
            for about in d.get("relatedInformation") or []:
                where = lsp.to_path(about["location"]["uri"])
                if where:
                    found.append([*place(about["location"]["range"]["start"], lines_of(where)), 2, about["message"], where])
        if not run.found.get(path):
            run.found.pop(path, None)
    doc = next((d for d in _docs.values() if d.path == path), None)
    if doc:
        look_for_fixes(doc.view)
    for window in _windows(run) if path else sublime.windows():
        _to_hook("L", {"window": window.id(), "server": run.name, "root": run.root, "path": path, "found": found})


# Going places

def server_for(view, what):
    """The file and the server that can do this in it."""
    doc = _docs.get(view.buffer_id()) if view else None
    run = next((r for r in doc.servers if r.server.ready and r.can(what)), None) if doc else None
    return (doc, run) if run else (None, None)


def position(view, point):
    row, col = view.rowcol_utf16(point)
    return {"line": row, "character": col}


def at_point(doc, view, point):
    return {"textDocument": {"uri": doc.uri}, "position": position(view, point)}


def places(result):
    """[(path, line, column)] of what a server answers, from 1."""
    found = []
    for r in [result] if isinstance(result, dict) else result or []:
        path = lsp.to_path(r.get("targetUri") or r.get("uri", ""))
        at = (r.get("targetSelectionRange") or r.get("range") or {}).get("start")
        if path and at:
            place = path, at["line"] + 1, len(before(lines_of(path)(at["line"]), at["character"])) + 1
            if place not in found:
                found.append(place)
    return found


def go(window, view, found, side_by_side=False, first=0):
    """Open the only place, or let the user choose."""
    flags = sublime.ENCODED_POSITION | (sublime.ADD_TO_SELECTION | sublime.SEMI_TRANSIENT | sublime.CLEAR_TO_RIGHT if side_by_side else 0)
    if len(found) == 1:
        view.run_command("add_jump_record", {"selection": [[r.a, r.b] for r in view.sel()]})
        window.open_file("%s:%d:%d" % found[0], flags)
        return
    folders = window.folders()
    name = lambda path: next((os.path.relpath(path, f) for f in folders if path.startswith(f + os.sep)), path)
    choose(window, view, [sublime.QuickPanelItem(lines_of(p)(l - 1).strip(), annotation="%s:%d" % (name(p), l)) for p, l, _ in found], found, flags, first)


def choose(window, view, items, found, flags=sublime.ENCODED_POSITION, first=0):
    """A list of places, that shows each one while going through it."""
    start, scroll = [[r.a, r.b] for r in view.sel()], view.viewport_position()

    def chosen(i):
        window.focus_view(view)
        view.sel().clear()  # going through the list moves it in this file
        view.sel().add_all([sublime.Region(a, b) for a, b in start])
        if i >= 0:
            view.run_command("add_jump_record", {"selection": start})
            window.open_file("%s:%d:%d" % found[i], flags)
        else:
            view.set_viewport_position(scroll, False)
    window.show_quick_panel(items, chosen, selected_index=first, on_highlight=lambda i: i >= 0 and window.open_file("%s:%d:%d" % found[i], sublime.ENCODED_POSITION | sublime.TRANSIENT))


def goto(window, view, point, what="definition", side_by_side=False):
    """what: definition, typeDefinition, declaration or implementation. Returns whether a server is asked."""
    doc, run = server_for(view, what + "Provider")
    if not run:
        return False

    def answered(result):
        found = places(result)
        if found:
            go(window, view, found, side_by_side)
        else:
            window.status_message("No %s found" % what)
    run.server.ask("textDocument/" + what, at_point(doc, view, point), answered)
    return True


# About a place in a file

def known(view):
    """Whether a server knows the file."""
    return view.buffer_id() in _docs


def text_of(path):
    """A file as it is now, unsaved edits included."""
    doc = next((d for d in _docs.values() if d.path == path), None)
    if doc:
        return doc.text()
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def syntax_of(view, path):
    """The syntax of a file; the one of the view if it is the same language, as a header's name may say another."""
    found = sublime.find_syntax_for_file(path)
    return view.syntax() if not found or os.path.splitext(path)[1] == ".h" else found


def _span(view, where):
    point = lambda p: view.text_point_utf16(p["line"], p["character"], clamp_column=True)
    return sublime.Region(point(where["start"]), point(where["end"]))


def wrong_at(view, point):
    """[(diagnostic, name of the server)] at a point."""
    doc = _docs.get(view.buffer_id())
    found = []
    for run in doc.servers if doc else ():
        for d in run.found.get(doc.path, []):
            span = _span(view, d["range"])
            if span.empty():  # as it is underlined
                span = view.word(span.a)
            if span.contains(point) and d not in [f for f, _ in found]:
                found.append((d, run.config["cmd"][0].rpartition("/")[2]))
    return sorted(found, key=lambda f: f[0].get("severity", 1))


def _ask_all(view, point, asks, done):
    """Ask each server that can: asks: [(what it has to have, method, more parameters)]. done([(method, server, result)])."""
    doc = _docs.get(view.buffer_id())
    todo = [(run, method, more) for run in doc.servers if run.server.ready for what, method, more in asks if run.can(what)] if doc else []
    answers, left = [None] * len(todo), [len(todo)]
    if not todo:
        done([])

    def answered(i, result):
        answers[i] = todo[i][1], todo[i][0], result
        left[0] -= 1
        if not left[0]:
            done(answers)
    for i, (run, method, more) in enumerate(todo):
        run.server.ask(method, dict(at_point(doc, view, point), **more), lambda result, i=i: answered(i, result))


def explain(view, point, done):
    """done(texts of the servers, places where it is defined)."""
    def answered(answers):
        texts = [r["contents"] for m, _, r in answers if m == "textDocument/hover" and r and r.get("contents")]
        found = [p for m, _, r in answers if m == "textDocument/definition" for p in places(r)]
        done(texts, found)
    _ask_all(view, point, [("hoverProvider", "textDocument/hover", {}), ("definitionProvider", "textDocument/definition", {})], answered)


def fixes(view, point, done):
    """done([(server, action)]): what would correct the errors at a point."""
    doc = _docs.get(view.buffer_id())
    out, left = [], []
    for run in doc.servers if doc else ():
        wrong = [d for d in run.found.get(doc.path, []) if any(d is w for w, _ in wrong_at(view, point))]
        if run.can("codeActionProvider") and wrong:
            left.append(run)
            start = min((d["range"]["start"] for d in wrong), key=lambda p: (p["line"], p["character"]))
            end = max((d["range"]["end"] for d in wrong), key=lambda p: (p["line"], p["character"]))

            def answered(result, run=run):
                for a in result or []:
                    if not a.get("disabled") and a.get("kind", "quickfix").startswith("quickfix"):
                        out.append((run, a))
                left.remove(run)
                if not left:
                    done(out)
            run.server.ask("textDocument/codeAction", {"textDocument": {"uri": doc.uri}, "range": {"start": start, "end": end},
                                                       "context": {"diagnostics": [plain(d) for d in wrong], "only": ["quickfix"], "triggerKind": 1}}, answered)
    if not left:
        done(out)


def run_action(window, run, action):
    def do(a):
        a = a or action
        if a.get("edit"):
            apply(window, a["edit"])
        command = a.get("command")
        if command:
            command = command if isinstance(command, dict) else a
            run.server.ask("workspace/executeCommand", {"command": command["command"], "arguments": command.get("arguments", [])}, lambda _: None)
    can = run.can("codeActionProvider")
    if not action.get("edit") and not isinstance(action.get("command"), str) and isinstance(can, dict) and can.get("resolveProvider"):
        run.server.ask("codeAction/resolve", action, do)
    else:
        do(action)


# Changing files

def edits_of(edit):
    """[(path, version or None, its edits)] of a WorkspaceEdit."""
    if edit.get("documentChanges"):
        return [(lsp.to_path(c["textDocument"]["uri"]), c["textDocument"].get("version"), c["edits"]) for c in edit["documentChanges"] if "edits" in c]
    return [(lsp.to_path(uri), None, edits) for uri, edits in (edit.get("changes") or {}).items()]


def apply(window, edit):
    """Change files: open ones in their tab, others in a new one. Nothing is saved."""
    front = window.active_view()
    for path, version, edits in edits_of(edit):
        doc = next((d for d in _docs.values() if d.path == path), None)
        if doc and version is not None and version != doc.version:
            window.status_message("%s was changed meanwhile" % os.path.basename(path))
            continue
        view = doc.view if doc else window.find_open_file(path) or window.open_file(path)
        _apply_once_loaded(view, edits)
    if front and front != window.active_view():
        window.focus_view(front)


def _apply_once_loaded(view, edits):
    if view.is_loading():
        sublime.set_timeout(lambda: _apply_once_loaded(view, edits), 50)
    else:
        view.run_command("stmod_edits", {"edits": edits})


def edit(view, token, edits):
    """All of them are about the text as it was: from the last to the first."""
    spans = [(_span(view, e["range"]), i, e["newText"].replace("\r\n", "\n")) for i, e in enumerate(edits)]
    for span, _, text in sorted(spans, key=lambda s: (s[0].begin(), s[1]), reverse=True):
        view.replace(token, span, text)


def format_file(view):
    doc, run = server_for(view, "documentFormattingProvider")
    if not run:
        return
    settings, version = view.settings(), doc.version

    def answered(edits):
        if edits and version == doc.version:
            view.run_command("stmod_edits", {"edits": edits})
    run.server.ask("textDocument/formatting", {"textDocument": {"uri": doc.uri}, "options": {
        "tabSize": settings.get("tab_size", 4), "insertSpaces": bool(settings.get("translate_tabs_to_spaces")),
        "trimTrailingWhitespace": bool(settings.get("trim_trailing_white_space_on_save"))}}, answered)


def look_for_fixes(view):
    """So that the menu can tell whether the errors on the screen have one."""
    doc = _docs.get(view.buffer_id())
    for run in doc.servers if doc else ():
        wrong = run.found.get(doc.path, [])[:100]
        if not run.can("codeActionProvider") or not wrong:
            continue
        for d in wrong:
            if _span(view, d["range"]).intersects(view.visible_region()) and "stmod_fix" not in d:
                d["stmod_fix"] = False

                def answered(result, d=d):
                    d["stmod_fix"] = any(not a.get("disabled") and a.get("kind", "quickfix").startswith("quickfix") for a in result or [])
                run.server.ask("textDocument/codeAction", {"textDocument": {"uri": doc.uri}, "range": d["range"], "context": {
                    "diagnostics": [plain(d)], "only": ["quickfix"], "triggerKind": 2}}, answered)


def plain(diagnostic):
    return {k: v for k, v in diagnostic.items() if k != "stmod_fix"}


def fixable(view, point):
    return any(d.get("stmod_fix") for d, _ in wrong_at(view, point))
