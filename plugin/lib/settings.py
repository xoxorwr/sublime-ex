"""The Settings tab: what can be set, as the packages declare it, what the user has set, and setting it.
Comments and order of the user's files stay: Sublime saves what is set, and `without` takes out what is back to its default,
as Sublime would leave it there as a comment."""
import json
import os
import re
import tempfile

import sublime

from . import ipc

PREFERENCES = "Preferences.sublime-settings"
ENDING = ".sublime-settings"
PLATFORM = re.compile(r"(.+) \((Linux|OSX|Windows)\)$")
LONGEST = 200  # of a value that is typed in the tab
# Files of Sublime itself that are not about the editor.
SPECIAL = {"Side Bar", "Minimap", "Distraction Free", "Find Results", "Console"}
# What the comments do not say in a way that `_choices` reads.
CHOICES = {
    "word_wrap": ["auto", True, False], "auto_find_in_selection": [False, True, "find_only", "replace_only"],
    "default_line_ending": ["system", "windows", "unix"], "file_tab_style": ["rounded", "square", "angled"],
}
CHOOSERS = {"color_scheme": "select_color_scheme", "theme": "select_theme"}  # Sublime's own
SECTIONS = [(name, re.compile(what)) for name, what in (
    ("Font and Colors", r"^(color_|light_|dark_|font|default_font|theme|themed|file_icon)"),
    ("Side Bar and Tabs", r"side_?bar|_tabs?(_|$)|tabs|folder_labels|inactive_sheet|preview_on|show_git_status$|tree_|navigation"),
    ("Completion", r"^(auto_complete|tab_completion|ignored_snippets)"),
    ("Indentation and Wrapping", r"^(tab_size|translate|use_tab|detect_ind|auto_indent|smart|indent_|trim_auto|word_wrap|wrap|shift_tab|draw_centered)"),
    ("Caret and Lines", r"^(caret|block_caret|highlight_(l|g)|line_|gutter|margin|fold_|fade|mini_diff|ruler|scroll|move_to|relative|draw_|control_ch"
                        r"|selection_d|match_|minimap|always_show)"),
    ("Find", r"find|regex_auto"),
    ("Files and Saving", r"save|encoding|line_ending|file|hot_exit|remember|patterns|recent"),
    ("Index and Goto", r"^(index|goto|show_definitions)"),
    ("Windows", r"window|menu|status|show_(enc|line|ind|syn|full|rel|proj)|scale|hardware|native|scroll_bars|animation|popup|adaptive|click_through|pointer"),
)]

_declared = {}  # file: {key: _Setting}
_files = {}     # group in the tab: its files
EMPTY = "{\n\t\n}\n"
_asked = False  # whether the tab was ever shown
_due = 0


class _Setting:
    def __init__(self, package, file, key, raw, default, about):
        self.package, self.file, self.key, self.raw, self.default, self.about = package, file, key, raw, default, about


TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|[{}\[\],:]|\n|[^\s{}\[\],:"/]+', re.S)


def declarations(text, spans=None):
    """[(key, value as it is written, the comment above it)] of a settings file. spans: gets {key: (start, end)}, with the comma."""
    out, about, fresh = [], [], False  # fresh: a comment started since the last value
    depth, key, start, end, lines = 0, None, None, 0, 0  # start, end: of the value
    first = 0  # where the key starts

    def value(comma=0):
        nonlocal key, start
        if key is not None and start is not None:
            if spans is not None:
                spans[key] = first, comma or end
            out.append((key, text[start:end].strip(), "\n".join(about)))
        key = start = None
    for m in TOKEN.finditer(text):
        t = m.group()
        if t == "\n":
            lines += 1
            if lines == 2 and key is None:  # an empty line: what is above is about something else
                about, fresh = [], False
            continue
        if t.startswith(("//", "/*")):
            if key is None and lines:  # not one behind a value
                about = about if fresh else []
                fresh = True
                about += [line.strip(" \t*") for line in (t[2:] if t[1] == "/" else t[2:-2]).split("\n")]
            lines = 0 if key is None and lines else lines
            continue
        if t in "{[":
            if depth == 1 and key is not None and start is None:
                start = m.start()
            depth += 1
            end = m.end()
        elif t in "}]":
            depth -= 1
            if depth == 0:
                value()
            end = m.end()
        elif depth == 1 and t == ",":
            value(m.end())
        elif depth == 1 and key is None and t[0] == '"':
            key, fresh, first = json.loads(t), False, m.start()
        elif depth == 1 and t != ":" and start is None:
            start = m.start()
        if t not in "{}[],":
            end = m.end()
        lines = 0
    return out


def _paragraphs(about):
    """The lines of a comment that belong together joined."""
    out = []
    for line in about.split("\n"):
        if not line:
            out.append("")
        elif out and out[-1] and not line.startswith(("- ", "* ")):
            out[-1] += " " + line
        else:
            out.append(line)
    return [p for p in out if p]


def choices(key, default, about):
    """The values that it can have, if its comment lists them."""
    if key in CHOICES:
        return CHOICES[key]
    if not isinstance(default, (str, bool)) or re.search(r"\bcombine", about):
        return []
    found = re.findall(r'^[-*] "([^"]*)"', about, re.M)
    if not found:
        said = re.search(r'(?:valid|possible|allowed|supported) (?:values|options)[^".]*((?:"[^"]*"[ ,]*(?:and |or )?)+)', " ".join(about.split("\n")), re.I)
        found = re.findall(r'"([^"]*)"', said.group(1)) if said else []
    return found if len(found) > 1 and (isinstance(default, bool) or default in found) else []


def _read():
    """What the packages declare."""
    _declared.clear()
    syntaxes = {os.path.splitext(os.path.basename(s.path))[0] for s in sublime.list_syntaxes()}
    here = {"linux": "Linux", "osx": "OSX", "windows": "Windows"}[sublime.platform()]
    files = []
    for path in sublime.find_resources("*" + ENDING):
        package, name = path.split("/")[1], os.path.basename(path)[:-len(ENDING)]
        platform = PLATFORM.match(name)
        base = platform.group(1) if platform else name
        if package == "User" or (platform and platform.group(2) != here) or "Widget" in base or base in SPECIAL:
            continue
        files.append((base != PREFERENCES[:-len(ENDING)], bool(platform), package != "Default", package, base, path))
    for _, platform, _, package, base, path in sorted(files):
        try:
            text = sublime.load_resource(path)
            values = sublime.decode_value(text) or {}
        except (OSError, ValueError):
            continue
        known = _declared.setdefault(base + ENDING, {})
        for key, raw, about in declarations(text):
            if key not in values or (base in syntaxes and (not about or key in _declared.get(PREFERENCES, {}))):
                continue  # what a language changes of Sublime's own
            if key in known:  # for this system, or once more in another package
                known[key].default, known[key].raw = values[key], raw
            else:
                known[key] = _Setting(package, base + ENDING, key, raw, values[key], about)
    return syntaxes


def _path(file):
    return os.path.join(sublime.packages_path(), "User", file)


def _of_user(file):
    """What is in the user's file, None if it can't be read."""
    try:
        with open(_path(file), encoding="utf-8") as f:
            text = f.read()
        return (sublime.decode_value(text) or {}) if text.strip() else {}
    except FileNotFoundError:
        return {}
    except (OSError, ValueError):
        return None


def _short(value):
    text = value if isinstance(value, str) else json.dumps(value, ensure_ascii=False)
    text = text or '""'
    return text if len(text) <= 60 else text[:59] + "…"


def _kind(s, value):
    if s.key in CHOOSERS and s.file == PREFERENCES or choices(s.key, s.default, s.about):
        return "c"
    if isinstance(value, bool):
        return "b"
    if isinstance(value, (int, float)):
        return "n"
    return "s" if isinstance(value, str) and len(value) <= LONGEST and "\n" not in value else "o"


def _section(s):
    if s.file != PREFERENCES or s.package != "Default":
        return ""
    return next((name for name, what in SECTIONS if what.search(s.key)), "Other")


def _all():
    """[[group, [[section, [setting]]]]], a setting as the tab wants it: [file, key, kind, value, default, about, elsewhere]; default
    is None if it is not changed."""
    syntaxes = _read()
    files = sorted(n for n in os.listdir(os.path.join(sublime.packages_path(), "User")) if n.endswith(ENDING))
    mine = {file: _of_user(file) or {} for file in set(files) | set(_declared)}
    groups = {}
    _files.clear()

    def add(group, section, setting):
        if setting[0] not in _files.setdefault(group, []):
            _files[group].append(setting[0])
        groups.setdefault(group, {}).setdefault(section, []).append(setting)
    names = {"Default": "Sublime Text", __package__.split(".")[0]: "Sublime Ex"}
    for file, known in _declared.items():
        for s in known.values():
            set_ = s.key in mine[file] and mine[file][s.key] != s.default
            value = mine[file][s.key] if set_ else s.default
            shown = value if isinstance(value, str) else _short(value)
            kind = _kind(s, value)
            if kind == "o":
                shown = "%d value%s" % (len(value), "" if len(value) == 1 else "s") if isinstance(value, (list, dict)) and value else \
                    "empty" if isinstance(value, (list, dict)) else _short(value)
            other = [["In %s files: %s" % (name[:-len(ENDING)], _short(mine[name][s.key])), name] for name in files
                     if file == PREFERENCES and name[:-len(ENDING)] in syntaxes and s.key in mine[name]]
            add(names.get(s.package, s.package), _section(s), [file, s.key, kind, shown, _short(s.default) if set_ else None, _paragraphs(s.about), other[:5]])
    for file in files:
        name = file[:-len(ENDING)]
        known = _declared.get(file)
        if known is None and (name in syntaxes or name in SPECIAL or "Widget" in name or PLATFORM.match(name)):
            continue
        for key, value in mine[file].items():
            if known is not None and (key in known or name in syntaxes):
                continue
            group = names.get(next(iter(known.values())).package, next(iter(known.values())).package) if known else "Not Installed"
            add("Sublime Text" if file == PREFERENCES else group, "Unknown" if known else name,
                [file, key, "u", _short(value), None, ["It is in your file, but no installed package declares it."], []])
    order = [name for name, _ in SECTIONS] + ["Other", "", "Unknown"]
    first = ["Sublime Text", "Sublime Ex"]
    rank = lambda g: (first.index(g) if g in first else 3 if g == "Not Installed" else 2, g.lower())
    return [[g, sorted(groups[g].items(), key=lambda s: order.index(s[0]) if s[0] in order else -1)] for g in sorted(groups, key=rank)]


def send():
    """Give the tab what it shows."""
    global _asked
    _asked = True
    folder = os.path.dirname(os.environ.get("STMOD_HOOK_SOCKET", ""))
    if not folder:
        return
    fd, path = tempfile.mkstemp(prefix="stmod-settings-", dir=folder)
    with open(fd, "w", encoding="utf-8") as f:
        json.dump(_all(), f)
    if not ipc.send("Q " + path):
        os.unlink(path)


def changed():
    """Something was set, maybe not by us."""
    global _due
    if not _asked:
        return
    _due += 1
    mine = _due
    sublime.set_timeout_async(lambda: mine == _due and send(), 100)


def saved(view):
    if (view.file_name() or "").endswith(ENDING):
        changed()


# Setting

def without(text, key):
    """A settings file without one of its settings, None if that is not sure to be right."""
    spans = {}
    try:
        values = sublime.decode_value(text)
        declarations(text, spans)
        start, end = spans[key]
        line, line_end = text.rfind("\n", 0, start) + 1, text.find("\n", end)
        if not text[line:start].strip():
            if line_end >= 0 and not text[end:line_end].strip():
                start, end = line, line_end + 1
            else:
                end += len(text[end:]) - len(text[end:].lstrip(" \t"))  # what follows takes its place
        out = text[:start] + text[end:]
        del values[key]
        return out if (sublime.decode_value(out) or {}) == values else None
    except (KeyError, ValueError, TypeError):
        return None


def _text(file):
    try:
        with open(_path(file), encoding="utf-8", newline="") as f:
            return f.read()
    except (OSError, UnicodeDecodeError):
        return ""


_jobs = []  # changes to make, one after the other: Sublime writes a file a moment after it was told to


def _next():
    if _jobs:
        try:
            _jobs[0]()
        except Exception as e:  # the others still have to come
            sublime.error_message("Could not change the setting: %s" % e)
            _done()


def _done():
    _jobs.pop(0)
    changed()
    _next()


def _do(job):
    """job: ends with _done."""
    _jobs.append(job)
    if len(_jobs) == 1:
        _next()


def _set(file, key, value=None, erase=False):
    if _of_user(file) is None:
        sublime.error_message("%s can't be read. Correct it first." % file)
        sublime.active_window().open_file(_path(file))
        _done()
        return
    settings, old = sublime.load_settings(file), _text(file)
    if erase:
        new = without(old, key)
        settings.erase(key)
        if new is not None:
            with open(_path(file), "w", encoding="utf-8", newline="") as f:
                f.write(new)
            _done()
            return
    else:
        settings.set(key, value)
    sublime.save_settings(file)

    def wait(tries=50):
        if _text(file) == old and tries:
            sublime.set_timeout(lambda: wait(tries - 1), 20)
        else:
            _done()
    wait()


def _now(s):
    return sublime.load_settings(s.file).get(s.key, s.default)


def _apply(s, value):
    """Only what is not the default stays in the file."""
    if value == s.default and isinstance(value, bool) == isinstance(s.default, bool):
        if s.key in (_of_user(s.file) or {}):
            _set(s.file, s.key, erase=True)
        else:
            _done()
    else:
        _set(s.file, s.key, value)


def _open(file, key):
    """Its place in the user's file; a setting that is not there yet is written, to be saved by the user."""
    view = sublime.active_window().open_file(_path(file))

    def loaded():
        if view.is_loading():
            sublime.set_timeout(loaded, 50)
            return
        if not key:
            return
        place = '^[ \\t]*' + re.escape(json.dumps(key)) + r'\s*:'
        at = view.find(place, 0)
        if at.a < 0:
            s = _declared.get(file, {}).get(key)
            view.run_command("stmod_insert_setting", {"text": "%s: %s," % (json.dumps(key), "{}" if not s or isinstance(s.default, dict) else s.raw)})
            at = view.find(place, 0)
        if at.a >= 0:
            view.sel().clear()
            view.sel().add(at.b)
            view.show_at_center(at.b)
    loaded()


def _open_file(file):
    """The user's file. If there is none it is made when the user saves it."""
    window = sublime.active_window()
    if os.path.exists(_path(file)) or window.find_open_file(_path(file)):
        window.open_file(_path(file))
        return
    window.run_command("open_file", {"file": _path(file), "contents": EMPTY.replace("\t", "\t$0")})
    view = window.active_view()
    if view and view.file_name() == _path(file):
        view.set_scratch(True)  # nothing to save yet
        view.settings().set("stmod_new_settings", True)
        sublime.set_timeout(lambda: view.set_viewport_position((0, 0), False), 50)


def modified(view):
    if view.settings().get("stmod_new_settings") and view.substr(sublime.Region(0, view.size())) != EMPTY:
        view.settings().erase("stmod_new_settings")
        view.set_scratch(False)


def _open_files(group):
    files = _files.get(group, [])
    if len(files) == 1:
        _open_file(files[0])
    elif files:
        sublime.active_window().show_quick_panel(files, lambda i: i >= 0 and _open_file(files[i]), placeholder="Settings file")


def insert(view, edit, text):
    first = view.find(r"^\s*\{", 0)
    if first.a < 0:
        view.insert(edit, view.size(), "{\n\t%s\n}\n" % text)
    else:
        view.insert(edit, first.b, "\n\t" + text)


def _choose(s):
    window = sublime.active_window()
    if s.key in CHOOSERS and s.file == PREFERENCES:
        window.run_command(CHOOSERS[s.key])
        return
    now, values = _now(s), list(choices(s.key, s.default, s.about))
    if isinstance(s.default, bool) and s.default not in values:
        values = [True, False] + values
    same = lambda a, b: a == b and type(a) == type(b)
    if not any(same(v, now) for v in values):
        values.insert(0, now)
    items = [sublime.QuickPanelItem(v if isinstance(v, str) and v else json.dumps(v), annotation="default" if same(v, s.default) else "") for v in values]
    window.show_quick_panel(items, lambda i: i >= 0 and _do(lambda: _apply(s, values[i])), selected_index=next(i for i, v in enumerate(values) if same(v, now)),
                            placeholder=s.key)


def message(what, rest):
    if what == "ask":
        sublime.set_timeout_async(send)
        return
    if what == "file":
        _open_files(rest)
        return
    file, key, *text = rest.split("\t", 2)
    s = _declared.get(file, {}).get(key)
    if what == "open":
        _open(file, key)
    elif what == "remove":
        _do(lambda: _set(file, key, erase=True))
    elif not s:
        return
    elif what == "reset":
        _do(lambda: _apply(s, s.default))
    elif what == "toggle":
        _do(lambda: _apply(s, not _now(s)))
    elif what == "choose":
        _choose(s)
    elif what == "set":
        value = text[0] if text else ""
        if _kind(s, _now(s)) == "n":
            try:
                value = json.loads(value)
            except ValueError:
                value = None
            if isinstance(value, bool) or not isinstance(value, (int, float)):
                sublime.status_message("%s has to be a number" % key)
                return
        _do(lambda: _apply(s, value))


def start():
    prefs = sublime.load_settings(PREFERENCES)
    prefs.clear_on_change("stmod_settings")
    prefs.add_on_change("stmod_settings", changed)
