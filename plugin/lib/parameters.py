"""Help with the parameters of the call that is being typed."""
import json

import sublime

from . import code, ipc, language, options

_now = None  # view, what the server said, the overload that is shown, whether the user chose it
_asking = 0
_wanted = None  # view, line: a call was completed there, but the server may need more of it to help


def shown(view):
    return bool(_now) and _now[0] == view


def several(view):
    return shown(view) and len(_now[1]["signatures"]) > 1


def _trigger(view, run, kind):
    return (run.can("signatureHelpProvider") or {}).get(kind) or []


def typed(view):
    """After a change of the text, or of the place in it."""
    doc, run = language.server_for(view, "signatureHelpProvider")
    if not run or len(view.sel()) != 1 or not options.get("lsp_parameters"):
        hide()
        return
    global _wanted
    at = view.sel()[0].b
    if _wanted and _wanted != (view, view.rowcol(at)[0]):
        _wanted = None
    before = view.substr(at - 1) if at else ""
    if shown(view):
        ask(view, {"triggerKind": 3, "isRetrigger": True, "activeSignatureHelp": dict(_now[1], activeSignature=_now[2])})
    elif language.just_typed(view) and before in _trigger(view, run, "triggerCharacters") and view.match_selector(max(0, at - 1), "- comment - string"):
        ask(view, {"triggerKind": 2, "triggerCharacter": before, "isRetrigger": False})


    elif _wanted and language.just_typed(view):
        ask(view)


def completed(view):
    """A call was inserted."""
    if not options.get("lsp_parameters"):
        return
    global _wanted
    _wanted = view, view.rowcol(view.sel()[0].b)[0]
    ask(view)


def ask(view, context=None):
    global _asking
    doc, run = language.server_for(view, "signatureHelpProvider")
    if not run:
        return
    _asking += 1
    mine, at = _asking, view.sel()[0].begin()  # a field that is filled in is selected

    def answered(help):
        global _now
        if mine != _asking:
            return
        if not help or not help.get("signatures") or view != sublime.active_window().active_view() or view.sel()[0].begin() != at:
            hide()
            return
        old = _now
        chosen = help.get("activeSignature") or 0
        same = old and old[0] == view and [s["label"] for s in old[1]["signatures"]] == [s["label"] for s in help["signatures"]]
        if same and old[3]:
            chosen = old[2]
        place = old[4] if old and old[0] == view and view.rowcol(old[4])[0] == view.rowcol(at)[0] and old[4] <= at else at
        _now = (view, help, min(chosen, len(help["signatures"]) - 1), bool(same and old[3]), place)
        _show()
    run.server.ask("textDocument/signatureHelp", dict(language.at_point(doc, view, at), context=context or {"triggerKind": 1, "isRetrigger": False}), answered)


def other(forward):
    """The next overload."""
    global _now
    if _now:
        view, help, chosen, _, place = _now
        _now = view, help, (chosen + (1 if forward else -1)) % len(help["signatures"]), True, place
        _show()


def hide():
    global _now, _asking
    _asking += 1  # an answer that comes now is too late
    if _now:
        _now = None
        ipc.send('A {"lines":[]}')


def _show():
    view, help, chosen, _, place = _now
    one = help["signatures"][chosen]
    label, parameters = one["label"], one.get("parameters") or []
    active = one.get("activeParameter")
    active = help.get("activeParameter") if active is None else active
    active = 0 if active is None else active
    span, about = None, ""
    if active < len(parameters):
        name = parameters[active]["label"]
        about = parameters[active].get("documentation")
        if isinstance(name, str):
            at = label.find(name, label.find("(") + 1)
            span = (at, at + len(name)) if at >= 0 else None
        else:
            span = len(language.before(label, name[0])), len(language.before(label, name[1]))
    width = max(40, min(88, int(view.viewport_extent()[0] / (view.em_width() or 8)) - 8))
    lines = code.wrap(code.mark(code.runs(view, label), span), width)
    more = code.lines(view, about or one.get("documentation"), width)[:6]
    x, y = view.text_to_window(place)
    count = len(help["signatures"])
    ipc.send("A " + json.dumps({
        "x": x, "y": y, "h": view.line_height(), "lines": lines + more, "note": "%d of %d" % (chosen + 1, count) if count > 1 else ""}, separators=(",", ":")))
