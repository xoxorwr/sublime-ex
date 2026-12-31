"""The Run tab: targets from the project file, breakpoints, and marks where programs are paused."""
import html
import json
import os
import re
import shlex
import shutil

import sublime

from . import ipc

FORMATTERS = (
    "Zig:  lib/lldb/pretty_printers.py in the folder of Zig 0.17; build with -fllvm",
    "Rust: lib/rustlib/etc/lldb_lookup.py in the folder that `rustc --print sysroot` prints,",
    "      and \"command source /path/to/lldb_commands\" if that is next to it",
    "Odin: base/runtime/odin_debugger.py in the folder of Odin",
    "D:    lldb_dlang.py from github.com/Pure-D/dlang-debug",
    'Go:   has one for gdb: "debugger": "gdb -x /path/to/go/src/runtime/runtime-gdb.py"',
)
_points = {}   # folder of the project: {path: [[line, on, condition]]}
_marks = {}    # window: [[path, line, whether it is the chosen program]]
_running = {}  # window: how many programs
_hovered = None  # view, position, text
_texts = {}  # view: {line: its text}, for the lines with a breakpoint
_due = {}  # breakpoints to move with their text: what to call


# Targets

def project_file(window):
    """The open project, or else the only one in the first folder. It may not exist yet."""
    if window.project_file_name():
        return window.project_file_name()
    if not window.folders():
        return None
    folder = window.folders()[0]
    try:
        names = [n for n in os.listdir(folder) if n.endswith(".sublime-project")]
    except OSError:
        names = []
    return os.path.join(folder, names[0] if len(names) == 1 else os.path.basename(folder) + ".sublime-project")


def program(name, folder):
    if os.sep in name:
        return os.path.normpath(os.path.join(folder, os.path.expanduser(name)))
    return shutil.which(name) or name


def debugger(target):
    """Its program with arguments, and what is wrong with it."""
    argv = shlex.split(target.get("debugger", ""))
    if not argv:
        argv = ["lldb-dap"] if shutil.which("lldb-dap") or not shutil.which("gdb") else ["gdb"]
    if os.path.basename(argv[0]) == "gdb" and not any("interpreter" in a for a in argv):
        argv += ["-q", "--interpreter=dap"]
    path = program(argv[0], os.path.expanduser("~"))  # lldb-dap needs to know its full path
    return [path] + argv[1:], "" if os.path.isfile(path) else "%s is not installed" % argv[0]


def command(system, folder):
    """What a build system of Sublime runs, and where."""
    build = system.get("shell_cmd") or system.get("cmd") or ""
    build = build if isinstance(build, str) else shlex.join(build)
    env = "".join("export %s=%s; " % (k, shlex.quote(v)) for k, v in (system.get("env") or {}).items())
    return env + build, os.path.normpath(os.path.join(folder, os.path.expanduser(system.get("working_dir", ""))))


def resolve(target, folder, systems):
    """What the hook needs of a target."""
    first = target.get("build", "")
    if first and first not in systems:
        raise ValueError('there is no build system with the name "%s"' % first)
    build, build_dir = command(systems[first], folder) if first else ("", "")
    folder = os.path.normpath(os.path.join(folder, os.path.expanduser(target.get("working_dir", ""))))
    out = {"name": target["name"], "dir": folder, "build": build, "build_dir": build_dir, "cmd": target.get("cmd", ""),
           "start": target.get("start", [])}
    if out["start"]:
        return out
    words, env = shlex.split(out["cmd"]), {}
    while words and re.match(r"\w+=", words[0]):
        key, _, value = words.pop(0).partition("=")
        env[key] = value
    if not words:
        raise ValueError('it needs a "cmd"')
    out["debugger"], out["problem"] = debugger(target)
    out["launch"] = {"name": target["name"], "type": "debug", "request": "launch", "program": program(words[0], folder), "args": words[1:],
                     "cwd": folder, "console": "integratedTerminal"}
    if env:
        out["launch"]["env"] = env
    if "--interpreter=dap" in out["debugger"] and os.path.basename(out["debugger"][0]) == "gdb":
        out["debugger"].append(out["launch"]["program"])  # else it gets breakpoints before it knows the program, and complains
    if os.path.basename(out["debugger"][0]).startswith("lldb-dap"):
        out["launch"]["enableAutoVariableSummaries"] = True  # what is in a struct, before opening it
        out["launch"]["customFrameFormat"] = "${function.name}"  # else those of D are only an address
    out["launch"].update(target.get("launch", {}))
    return out


def project(window):
    """What the project file says: its folder, build systems by name, and targets."""
    path = project_file(window)
    if not path or not os.path.isfile(path):
        return "", {}, []
    folder, file = os.path.split(path)
    known = {"project": path, "project_path": folder, "project_name": file, "project_base_name": os.path.splitext(file)[0], "folder": folder}
    known.update(window.extract_variables())
    try:
        with open(path, encoding="utf-8") as f:
            data = sublime.expand_variables(sublime.decode_value(f.read()) or {}, known)
        return folder, {b.get("name"): dict(b, **b.get(sublime.platform(), {})) for b in data.get("build_systems", [])}, data.get("run", [])
    except (OSError, ValueError, AttributeError, TypeError) as e:
        raise ValueError("%s: %s" % (file, e))


def targets(window):
    found = []
    try:
        folder, systems, listed = project(window)
    except ValueError as e:
        return [], str(e)
    for t in listed:
        try:
            found.append(resolve(t, folder, systems))
        except (KeyError, TypeError, AttributeError, ValueError) as e:
            name = t.get("name", "?") if isinstance(t, dict) else t
            return found, "Target %s: %s" % (name, "it needs a name" if isinstance(e, KeyError) else e)
    return found, ""


def build(window, system):
    """Sublime builds something and leaves it to us. It does not tell the name, so look for the same command."""
    view = window.active_view()
    folder = home(window) or os.path.dirname(view and view.file_name() or "") or os.path.expanduser("~")
    what, where = command(system, folder)
    try:
        name = next((n for n, s in project(window)[1].items() if n and command(s, folder) == (what, where)), "Build")
    except (ValueError, AttributeError, TypeError):
        name = "Build"
    send(window)
    if what:
        ipc.send("G B " + json.dumps({"name": name, "build": what, "dir": where}))


def edit_targets(window):
    """Open the project file; add an example if it has no targets. Nothing is saved."""
    path = project_file(window)
    if not path:
        sublime.status_message("Open a folder to add targets")
        return
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as f:
            text = f.read()
        try:
            has = "run" in (sublime.decode_value(text) or {})
        except ValueError:
            has = True  # it needs fixing first
    else:
        text, has = "", False
    view = window.open_file(path)

    def add():
        if view.is_loading():
            sublime.set_timeout(add, 50)
        elif not has and '"run"' not in view.substr(sublime.Region(0, view.size())):
            view.run_command("stmod_insert_target", {"empty": not text.strip()})
        else:
            at = view.find(r'"run"', 0)
            view.show(at if at.a >= 0 else 0)
    add()


def named(path, pattern, other):
    """The name that a build file gives."""
    try:
        with open(path, encoding="utf-8") as f:
            found = re.search(pattern, f.read(), re.M)
    except (OSError, ValueError):
        found = None
    return found.group(1) if found else other


def first_target(folder):
    """A build system, if one is found, and a target to start from, as text. Comments show what else there is, as few will look for it elsewhere."""
    name = os.path.basename(folder) or "app"
    build, cmd, extra = "", "./" + name, []
    has = {n for n in ("build.zig", "Cargo.toml", "dub.json", "dub.sdl", "CMakeLists.txt", "Makefile")
           if os.path.isfile(os.path.join(folder, n))}
    if "build.zig" in has:
        build, cmd = "zig build", "./zig-out/bin/" + name
        extra = ['"debugger": "gdb",  // lldb cannot show the variables of Zig']
    elif "Cargo.toml" in has:
        build, cmd = "cargo build", "./target/debug/" + named(os.path.join(folder, "Cargo.toml"), r'^name\s*=\s*"([^"]+)"', name)
    elif "dub.json" in has:
        build, cmd = "dub build", "./" + named(os.path.join(folder, "dub.json"), r'"name"\s*:\s*"([^"]+)"', name)
    elif "dub.sdl" in has:
        build, cmd = "dub build", "./" + named(os.path.join(folder, "dub.sdl"), r'^name\s+"([^"]+)"', name)
    elif "CMakeLists.txt" in has:
        build = "cmake -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build"
        cmd = "./build/" + named(os.path.join(folder, "CMakeLists.txt"), r"add_executable\s*\(\s*([\w.-]+)", name)
    elif "Makefile" in has:
        build = "make"
    lines = ['"name": %s,' % json.dumps(name), '"cmd": %s,' % json.dumps(cmd)]
    if build:
        lines.append('"build": %s,  // the build system to run first' % json.dumps(name))
    lines += extra
    if not extra:
        lines.append('// "debugger": "gdb",     instead of lldb')
    lines.append('// "working_dir": "bin",  folder to run in')
    if not extra:
        lines += ["", "// If strings or arrays look odd, give lldb a formatter for your language."]
        lines += ["// " + f for f in FORMATTERS]
        lines.append('// "launch": { "initCommands": ["command script import /path/to/formatter.py"] },')
    return build and entry(['"name": %s,' % json.dumps(name), '"target": "stmod_build",  // errors go to the Problems tab',
                            '"shell_cmd": %s,' % json.dumps(build)]), entry(lines)


def entry(lines):
    return "\n\t\t{\n" + "".join(("\t\t\t" + l if l else "") + "\n" for l in lines) + "\t\t}"


def insert_target(view, edit, empty):
    build, run = first_target(os.path.dirname(view.file_name()))
    if empty:
        view.insert(edit, 0, '{\n\t"folders":\n\t[\n\t\t{ "path": "." }\n\t]\n}\n')
    for key, text in (("run", run), ("build_systems", build)):
        if not text:
            continue
        listed = view.find(r'"%s"\s*:\s*\[' % key, 0)
        if listed.a < 0:
            text = '\n\t"%s":\n\t[%s\n\t]' % (key, text)
        at = listed.b if listed.a >= 0 else view.find(r"\{", 0).b
        rest = view.substr(sublime.Region(at, view.size())).strip()
        view.insert(edit, at, text + ("" if rest[:1] in "]}" else ","))
    at = view.find(r'(?<="cmd": ")[^"]*', view.find(r'"run"\s*:', 0).b)
    view.sel().clear()
    view.sel().add(at)
    view.show(at)


def save(ident):
    """Before a program starts: what is built and debugged should be what is on the screen."""
    window = sublime.Window(ident)
    if sublime.load_settings("Preferences.sublime-settings").get("save_all_on_build", True):
        for view in window.views():
            if view.file_name() and view.is_dirty():
                view.run_command("save", {"async": False})
    for move in list(_due.values()):
        move()
    send(window)
    ipc.send("G V %d" % ident)


def send(window=None):
    """Tell the hook about the targets and breakpoints of a window. It ignores what it knows."""
    active = sublime.active_window()
    window = window or active
    if not window:
        return
    found, problem = targets(window)
    points = [{"path": p, "line": l, "on": on, "condition": c} for p, all in sorted(_points.get(home(window), {}).items()) for l, on, c in all]
    ipc.send("G S " + json.dumps({"window": window.id(), "active": int(window == active), "file": project_file(window) or "", "targets": found, "problem": problem, "points": points}))


# Breakpoints. Each project has its own.

def home(window):
    return os.path.dirname(project_file(window) or "") if window else ""


def _of(view):
    return _points.get(home(view.window()), {})


def _store():
    return os.path.join(sublime.cache_path(), "stmod-breakpoints.json")


def load():
    try:
        with open(_store(), encoding="utf-8") as f:
            _points.update({h: {p: [list(b) for b in all] for p, all in files.items() if os.path.isfile(p)}
                            for h, files in json.load(f).items() if isinstance(files, dict)})
    except (OSError, ValueError, AttributeError):
        pass
    for view in _all_views():
        decorate(view)


def _save():
    try:
        with open(_store(), "w", encoding="utf-8") as f:
            json.dump(_points, f)
    except OSError:
        pass


def _all_views(path=None):
    return [v for w in sublime.windows() for v in w.views(include_transient=True) if v.file_name() and path in (None, v.file_name())]


def _line(view, number):
    return view.line(view.text_point(number - 1, 0))


def _remember(view):
    _texts[view.id()] = {b[0]: view.substr(_line(view, b[0])).strip() for b in _of(view).get(view.file_name(), [])}


def decorate(view):
    """Draw the breakpoints of a file, and where programs are paused in it."""
    path, n, window = view.file_name(), 0, view.window()
    if not window:
        return
    marks = _marks.get(window.id(), [])
    for n, (line, on, _) in enumerate(_of(view).get(path, []), 1):
        view.add_regions("stmod_point_%d" % n, [sublime.Region(view.text_point(line - 1, 0))], "region.redish" if on else "comment",
                         "circle" if on else "dot", sublime.HIDDEN)
    for i in range(n + 1, view.settings().get("stmod_points", 0) + 1):
        view.erase_regions("stmod_point_%d" % i)
    view.settings().set("stmod_points", n)
    for key, chosen in (("stmod_at", 1), ("stmod_at_others", 0)):
        lines = [_line(view, l) for p, l, c in marks if p == path and c == chosen]
        # Filled, the text would be hard to read in some color schemes.
        view.add_regions(key, lines, "region.yellowish" if chosen else "comment", "Packages/stmod/icons/arrow.png", sublime.DRAW_NO_FILL)
    _remember(view)


def _changed(folder, path):
    points = _points.get(folder, {})
    if not points.get(path):
        points.pop(path, None)
    for view in _all_views(path):
        decorate(view)
    _save()
    for window in sublime.windows():
        if home(window) == folder:
            send(window)


def toggle(view, line):
    """Add a breakpoint, or remove the one there is."""
    path = view.file_name()
    if not path:
        sublime.status_message("Save the file to add a breakpoint")
        return
    folder = home(view.window())
    all = _points.setdefault(folder, {}).setdefault(path, [])
    here = [b for b in all if b[0] == line]
    if here:
        all.remove(here[0])
    else:
        all.append([line, 1, ""])
        all.sort()
    _changed(folder, path)


def point(what, line, path):
    """From the list in the side bar."""
    path, _, text = path.partition("\n")
    folder = home(sublime.active_window())
    points = _points.get(folder, {})
    for b in list(points.get(path, [])):
        if b[0] == line:
            if what == "remove":
                points[path].remove(b)
            elif what == "condition":
                b[1:] = [1, text.strip()]
            else:
                b[1] = 1 - b[1]
    _changed(folder, path)


def modified(view):
    """Breakpoints stay with their line of text."""
    path = view.file_name()
    folder = home(view.window())
    points = _points.get(folder, {})
    if path not in points or (folder, path) in _due:
        return

    def follow():
        if not _due.pop((folder, path), None) or not view.is_valid() or path not in points:
            return
        moved = {}
        for n, b in enumerate(points[path], 1):
            at = view.get_regions("stmod_point_%d" % n)
            moved.setdefault(view.rowcol(at[0].a)[0] + 1 if at else b[0], b[1:])
        new = [[line] + rest for line, rest in sorted(moved.items())]
        if new != points[path]:
            points[path] = new
            _changed(folder, path)
        else:
            _remember(view)
    _due[folder, path] = follow
    sublime.set_timeout(follow, 300)


def reloaded(view):
    """Another program changed the file, which moved every mark to its start: find the lines by their text."""
    path = view.file_name()
    folder = home(view.window())
    points = _points.get(folder, {})
    _due.pop((folder, path), None)
    if path not in points:
        return
    lines = [l.strip() for l in view.substr(sublime.Region(0, view.size())).split("\n")]
    texts, moved = _texts.get(view.id(), {}), {}
    for line, *rest in points[path]:
        same = [n for n, text in enumerate(lines, 1) if text and text == texts.get(line)]
        moved.setdefault(min(same, key=lambda n: abs(n - line)) if same else min(line, len(lines)), rest)
    points[path] = [[line] + rest for line, rest in sorted(moved.items())]
    _changed(folder, path)


def closed(view):
    _texts.pop(view.id(), None)


def gutter_line(view, event):
    """The number of the line whose gutter was clicked."""
    if view.settings().get("is_widget") or not view.file_name():
        return None
    x, _ = view.window_to_layout((event["x"], event["y"]))
    margin = view.settings().get("margin") or 0
    if x - view.viewport_position()[0] >= -margin or not view.settings().get("gutter", True):
        return None
    return view.rowcol(view.window_to_text((event["x"], event["y"])))[0] + 1


# From the hook

def marks(text):
    global _hovered
    data = json.loads(text)
    if _hovered:  # that value may have changed
        sublime.View(_hovered[0]).hide_popup()
        _hovered = None
    window, at = data["window"], data["at"]
    old = {m[0] for m in _marks.get(window, [])}
    _running[window], _marks[window] = data["running"], at
    if data["show"]:
        for path, line, chosen in at:
            if chosen:
                sublime.Window(window).open_file("%s:%d" % (path, line), sublime.ENCODED_POSITION)
    for path in old | {m[0] for m in at}:
        for view in _all_views(path):
            decorate(view)


def hover(view, point):
    """Ask for the value of what is under the mouse, with what it is a part of: a->b.c"""
    word = view.word(point)
    window = view.window()
    if not window or not _marks.get(window.id()) or view.match_selector(point, "comment | string") or not re.match(r"[^\W\d]", view.substr(word)):
        return
    before = view.substr(sublime.Region(view.line(point).a, word.a))
    owner = re.search(r"(?:\w+(?:\[\w+\])*(?:\.|->|::))*$", before).group()
    ipc.send("G H %d %d %s" % (window.id(), view.id(), owner + view.substr(word)))
    global _hovered
    _hovered = (view.id(), word.a, owner + view.substr(word))


def answer(text):
    ident, _, data = text.partition(" ")
    if not _hovered or _hovered[0] != int(ident):
        return
    data, view = json.loads(data), sublime.View(int(ident))
    look = "<body style='margin:4px 8px'><b>%s</b> %s <i>%s</i></body>"
    view.show_popup(look % tuple(html.escape(t) for t in (_hovered[2], data["value"], data["type"])),
                    sublime.HIDE_ON_MOUSE_MOVE_AWAY, _hovered[1], 900)


def running():
    window = sublime.active_window()
    return bool(window and _running.get(window.id()))
