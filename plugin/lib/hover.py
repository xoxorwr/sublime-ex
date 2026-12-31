"""The popup under the mouse: the value while debugging, what is wrong there, and the code of what it is."""
import html
import json
import os
import re
import webbrowser

import sublime

from . import code, language, lsp, runner

CSS = """<style>
html { padding: 0; }
body { margin: 0; padding: 0; }
p { margin: 0.4rem 0.7rem; }
a { text-decoration: none; }
.part { padding: 0.35rem 0; border-top: 1px solid color(var(--foreground) alpha(0.18)); }
.first { padding: 0.35rem 0; }
.code { margin: 0 0.7rem; }
.dim { color: color(var(--foreground) alpha(0.6)); }
.error { color: var(--redish); } .warning { color: var(--yellowish); } .note { color: var(--bluish); }
.new { background-color: color(var(--yellowish) alpha(0.3)); }
.foot { padding: 0.3rem 0.7rem; border-top: 1px solid color(var(--foreground) alpha(0.18)); }
</style>"""
_now = None  # the _Hover of the mouse


class _Hover:
    def __init__(self, view, point):
        word = view.word(point)
        self.view, self.point, self.at = view, point, word.a if word.contains(point) else point
        self.name = None       # of the value
        self.value = self.wrong = self.text = ""
        self.all = ""          # the text with all of the code, if that is more
        self.place = None      # of the definition
        self.fixes, self.links = [], []
        self.shown = False

    def link(self, name, do, *args):
        self.links.append((do, args))
        text = html.escape(name, False)
        # Sublime takes no clicks between the words of a link. A long one has to wrap.
        return "<a href='%d'>%s</a>" % (len(self.links) - 1, text.replace(" ", "&nbsp;") if len(name) < 40 else text)

    def show(self):
        if _now is not self or not self.view.is_valid() or self.view.is_auto_complete_visible():
            return
        self.links = []
        text = "" if self.wrong else self.text  # one thing at a time
        parts = [p for p in (self.value, self._wrong(), text) if p]
        if not parts:
            return
        out = "".join("<div class='%s'>%s</div>" % ("part" if i else "first", p) for i, p in enumerate(parts))
        foot = [self.link("%s:%d" % (os.path.basename(self.place[0]), self.place[1]), self.go, self.place)] if self.place and text else []
        foot += [self.link("Show code" if self.place else "Show all", self.more)] if self.all and text else []
        if foot:
            out += "<div class='foot'>%s</div>" % " &nbsp; ".join(foot)
        out = "<body id='stmod-hover'>%s%s</body>" % (CSS, out)
        if self.shown and self.view.is_popup_visible():
            self.view.update_popup(out)
        elif not self.shown:
            self.shown = True
            width, height = self.view.viewport_extent()
            width = int(min(width, 900))
            self.view.show_popup(out, sublime.HIDE_ON_MOUSE_MOVE_AWAY, self._place(out + (self.all if text else ""), width), width, int(min(height * 0.6, 420)), self.clicked)

    def _place(self, out, most):
        """Where to show it: at the name, or as far to the left as it has to be to fit. Sublime cuts it off."""
        view, body = self.view, re.sub(r"(?s)<style>.*?</style>", "", out)
        lines = (html.unescape(re.sub(r"<[^>]*>", "", line)) for line in re.split(r"<br ?/?>|</div>|</p>|\n", body))
        wide = min(most, (max(map(len, lines)) + 4) * view.em_width())
        x, y = view.text_to_layout(self.at)
        left = view.viewport_position()[0]
        return view.layout_to_text((max(left, min(x, left + view.viewport_extent()[0] - wide)), y))

    def _wrong(self):
        out = []
        for d, server in self.wrong or ():
            kind = {1: "error", 2: "warning"}.get(d.get("severity", 1), "note")
            message = d["message"] if isinstance(d["message"], str) else d["message"].get("value", "")
            source = " ".join(str(t) for t in (d.get("source") or server, d.get("code", "")) if t not in ("", None))
            out.append("<p><span class='%s'>%s</span> <span class='dim'>%s</span></p>" % (
                kind, html.escape(message.strip(), False).replace("\n", "<br>"), html.escape(source, False)))
            for about in d.get("relatedInformation") or []:
                place = next(iter(language.places(about["location"])), None)
                if place:
                    out.append("<p><span class='dim'>%s</span> %s</p>" % (
                        html.escape(about["message"], False), self.link("%s:%d" % (os.path.basename(place[0]), place[1]), self.go, place)))
            links = [self.link(a["title"], self.fix, run, a) for run, a in self.fixes
                     if any(w["range"] == d["range"] for w in a.get("diagnostics") or [d])]
            links.append(self.link("Copy", self.copy, message))
            out.append("<p>%s</p>" % " &nbsp; ".join(links))
        return "".join(out)

    def clicked(self, href):
        if href.isdigit():
            do, args = self.links[int(href)]
            do(*args)
        elif href.startswith("file:"):
            self.view.window().open_file(lsp.to_path(href))
        else:
            webbrowser.open(href)

    def more(self):
        self.text, self.all = self.all, ""
        self.show()

    def go(self, place):
        self.view.hide_popup()
        language.go(self.view.window(), self.view, [place])

    def fix(self, run, action):
        self.view.hide_popup()
        language.run_action(self.view.window(), run, action)

    def copy(self, text):
        self.view.hide_popup()
        sublime.set_clipboard(text)


def start(view, point):
    global _now
    now = _now = _Hover(view, point)
    now.name = runner.ask_value(view, point)
    if not language.known(view) or view.is_auto_complete_visible() or not language.hover_wanted(view):
        return
    now.wrong = language.wrong_at(view, point)
    if now.wrong:
        def fixes(found):
            now.fixes = found
            if found:
                now.show()
        language.fixes(view, point, fixes)
    if view.match_selector(point, "comment") or view.substr(point).isspace():
        now.show()
        return

    def explained(texts, places):
        text = "".join(code.documentation(view, t) for t in texts)
        brief = ""
        now.place = places[0] if places else None
        if now.place == (view.file_name(), view.rowcol(now.at)[0] + 1, view.rowcol(now.at)[1] + 1):
            now.place = None  # this is it
        if now.place:
            path, line, _ = now.place
            lines = language.text_of(path).expandtabs(view.settings().get("tab_size", 4)).split("\n")
            if line <= len(lines):
                shown, own = code.source(lines, line - 1)
                comment, head, more = code.short(lines, line - 1)
                here = path == view.file_name()
                # The declaration of a local is on the screen already, and does not always say its type.
                if not (text and here and own == 1 and shown.count("\n") == 0):
                    syntax = language.syntax_of(view, path)
                    text = code.paint(view, shown, syntax)
                    if len(comment) > 3:
                        said = code.summary("\n".join(comment))
                        brief = ("<p>%s</p>" % html.escape(said, False) if said else "") + code.paint(view, "\n".join(head), syntax)
                    elif more:
                        brief = code.paint(view, "\n".join(comment + head), syntax)
        if not brief and text.count("<p>") > 3:  # what the server says is long
            brief = code.brief(view, texts[0])
        now.text, now.all = brief or text, text if brief else ""
        now.show()
    language.explain(view, point, explained)


def value(text):
    """From the hook: the value under the mouse."""
    ident, _, data = text.partition(" ")
    if not _now or not _now.name or _now.view.id() != int(ident):
        return
    data = json.loads(data)
    say = lambda v, new: "<span class='%s'>%s</span>" % ("new" if new else "", html.escape(v, False).replace("\n", "<br>"))
    parts = data["parts"]
    out = "<b>%s</b> " % html.escape(_now.name, False)
    if not parts or "{" not in data["value"]:
        out += "= %s " % say(data["value"], data["changed"])
    out += "<span class='dim'>%s</span>" % html.escape(data["type"], False)
    out += "".join("<br>&nbsp;&nbsp;%s = %s" % (html.escape(n, False), say(v, new)) for n, v, new in parts[:12])
    if len(parts) > 12:
        out += "<br>&nbsp;&nbsp;<span class='dim'>…</span>"
    _now.value = "<p>%s</p>" % out
    _now.show()


def value_changed():
    """The program went on: what the popup says may not be so any more."""
    global _now
    if _now and _now.value:
        _now.view.hide_popup()
        _now = None
