"""Colors of names as the language server sees them (semantic tokens), for color schemes with a rule for them."""
import sublime

from . import language

# What names are called in color schemes. Others, such as comments and numbers, the syntax does well.
SCOPES = {"namespace": "entity.name.namespace", "type": "support.type", "class": "support.class", "enum": "support.type.enum", "interface": "support.type.interface",
          "struct": "support.type.struct", "typeParameter": "support.type.parameter", "parameter": "variable.parameter", "variable": "variable.other",
          "property": "variable.other.member", "enumMember": "constant.other.enum", "function": "variable.function", "method": "variable.function",
          "macro": "support.macro", "decorator": "variable.annotation"}
_asked = {}  # view: number of its latest request
_drawn = {}  # view: names of its regions


def _wanted(view):
    """Text in a region gets the region's color only if the scheme gives it a background too."""
    return "background" in view.style_for_scope("meta.semantic-token")


def refresh(view):
    """Ask again, once the typing stops."""
    _asked[view.id()] = now = _asked.get(view.id(), 0) + 1
    sublime.set_timeout(lambda: now == _asked.get(view.id()) and _ask(view, now), 300)


def closed(view):
    _asked.pop(view.id(), None)
    _drawn.pop(view.id(), None)


def _ask(view, number):
    doc, run = language.server_for(view, "semanticTokensProvider")
    if not run or not _wanted(view) or not run.can("semanticTokensProvider").get("full"):
        _draw(view, {})
        return
    version = doc.version

    def answered(result):
        if result and number == _asked.get(view.id()) and version == doc.version:
            _draw(view, _regions(view, run.can("semanticTokensProvider")["legend"]["tokenTypes"], result.get("data") or []))
    run.server.ask("textDocument/semanticTokens/full", {"textDocument": {"uri": doc.uri}}, answered)


def _regions(view, types, data):
    found, line, start = {}, 0, 0
    for i in range(0, len(data) - 4, 5):
        down, right, length, kind, _ = data[i:i + 5]
        line, start = line + down, right if down else start + right
        name = types[kind] if kind < len(types) else ""
        if name in SCOPES:
            a = view.text_point_utf16(line, start, clamp_column=True)
            found.setdefault(name, []).append(sublime.Region(a, view.text_point_utf16(line, start + length, clamp_column=True)))
    return found


def _draw(view, found):
    old = _drawn.get(view.id(), set())
    for name in old - set(found):
        view.erase_regions("stmod_token_" + name)
    for name, regions in found.items():
        view.add_regions("stmod_token_" + name, regions, "meta.semantic-token.%s %s" % (name.lower(), SCOPES[name]), flags=sublime.DRAW_NO_OUTLINE | sublime.NO_UNDO)
    _drawn[view.id()] = set(found)
