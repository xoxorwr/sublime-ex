"""Shows code and texts of language servers as HTML for popups."""
import html
import re

import sublime

NAMES = {"c++": "cpp", "objective-c": "objc", "sh": "shell.bash", "shell": "shell.bash", "javascript": "js", "typescript": "ts"}


def paint(view, text, syntax=None):
    """Code in the colors of the view's color scheme."""
    panel = view.window().create_output_panel("stmod_code", True)
    settings = panel.settings()
    settings.set("color_scheme", view.settings().get("color_scheme"))
    settings.set("tab_size", view.settings().get("tab_size"))
    settings.set("translate_tabs_to_spaces", False)
    if syntax or view.syntax():
        panel.assign_syntax(syntax or view.syntax())
    panel.run_command("append", {"characters": text})
    out = panel.export_to_html(minihtml=True, font_size=False, font_family=False)
    return "<div class='code'>%s</div>" % re.sub(r"(?<!&nbsp;)(?<!<br>)&nbsp;(?!&nbsp;)", " ", out)  # so that long lines wrap


def _syntax(name):
    name = NAMES.get(name, name)
    found = sublime.find_syntax_by_scope("source." + name) or sublime.find_syntax_by_scope("text." + name)
    return found[0] if found else None


def _inline(text):
    """Bold, code and links of a line of Markdown."""
    out, at = "", 0
    for m in re.finditer(r"``? ?(.+?) ?``?(?!`)|\*\*(.+?)\*\*|\[([^\]]+)\]\((\S+?)(?: \"[^\"]*\")?\)|(?<!\w)[*_]([^\s*_][^*_]*)[*_](?!\w)|<?(https?://[^\s<>)]+)>?", text):
        code, bold, name, url, slanted, plain = m.groups()
        out += _plain(text[at:m.start()])
        at = m.end()
        link = url or plain
        if link:
            shown = _inline(name) if name else html.escape(plain)
            out += "<a href='%s'>%s</a>" % (html.escape(link, True), shown) if re.match(r"https?:|file:", link) else shown
        elif code:
            out += "<code>%s</code>" % html.escape(code)
        else:
            tag = "b" if bold else "i"
            out += "<%s>%s</%s>" % (tag, _inline(bold or slanted), tag)
    return out + _plain(text[at:])


def _plain(text):
    text = re.sub(r"\\([\\`*_{}\[\]()#+\-.!<>|~])", r"\1", text)
    return html.escape(html.unescape(text), False)


def markdown(view, text):
    out, code, lang, lines = [], None, "", []

    def flush():
        if lines:
            out.append("<p>%s</p>" % " ".join(lines))
            lines.clear()
    for line in text.replace("\r", "").split("\n"):
        fence = re.match(r"\s*(```+|~~~+)\s*([\w+#.-]*)", line)
        if code is not None:
            if fence and not fence.group(2):
                if "\n".join(code).strip():
                    out.append(paint(view, "\n".join(code).strip("\n"), _syntax(lang)))
                code = None
            else:
                code.append(line)
        elif fence:
            flush()
            code, lang = [], fence.group(2)
        elif not line.strip():
            flush()
        elif re.match(r"\s*([-*_])\s*(\1\s*){2,}$", line):
            flush()
        elif re.match(r"\s*#+\s", line):
            flush()
            out.append("<p><b>%s</b></p>" % _inline(line.strip().lstrip("#").strip()))
        elif re.match(r"\s*([-*+]|\d+\.)\s", line):
            flush()
            lines.append("• " + _inline(re.sub(r"^\s*([-*+]|\d+\.)\s+", "", line)))
        else:
            lines.append(_inline(line.strip()) + ("<br>" if line.endswith("  ") else ""))
    flush()
    if code and "\n".join(code).strip():
        out.append(paint(view, "\n".join(code), _syntax(lang)))
    return "".join(out)


def documentation(view, given):
    """HTML of a text as servers give them: a string, {kind, value}, {language, value}, or a list."""
    if not given:
        return ""
    if isinstance(given, list):
        return "".join(documentation(view, g) for g in given)
    if isinstance(given, str):
        return markdown(view, given)
    text = given.get("value", "")
    if "language" in given:
        return paint(view, text, _syntax(given["language"])) if text.strip() else ""
    if given.get("kind") == "plaintext":
        return "<p>%s</p>" % html.escape(text.strip(), False).replace("\n", "<br>") if text.strip() else ""
    return markdown(view, text)


def _indent(line):
    return len(line) - len(line.lstrip())


def _is_comment(line, marks):
    return any(line.startswith(m) for m in marks)


def source(lines, at, most=120):
    """The code of what line `at` declares: the comment above, the declaration and its body, as far as indentation tells.
    Returns (text, number of lines of the declaration itself)."""
    first = at
    marks = ("//", "/*", "/+", "*", "+/", "--", ";;", '"""', "@", "#[", "# ", "##", "template<", "template <")
    while first and first > at - most and lines[first - 1].strip() and _indent(lines[first - 1]) >= _indent(lines[at]):
        above = lines[first - 1].strip()
        end = next((o for c, o in (("*/", "/*"), ("+/", "/+")) if above.endswith(c)), None)
        if end:
            start = next((k for k in range(first - 1, max(first - most, -1), -1) if end in lines[k]), None)
            if start is None or not lines[start].strip().startswith(end):
                break
            first = start
        elif _is_comment(above, marks):
            first -= 1
        else:
            break
    last = at
    while last + 1 < len(lines) and last - at < most:
        line, own = lines[last + 1], _indent(lines[at])
        text = line.strip()
        if not text or _indent(line) > own:
            if lines[last].rstrip().endswith(";") and _indent(lines[last]) == own:
                break
            last += 1
            continue
        closes = _indent(line) == own and re.match(r"[})\]]|end\b", text)
        opens = _indent(line) == own and text.startswith("{") and not lines[last].rstrip().endswith((";", "}"))
        if not closes and not opens and not (_indent(line) == own and text.split()[0] == "where"):
            break
        last += 1
        if closes and not text.endswith(("{", "(", ",", ":")):
            break
    while last > at and not lines[last].strip():
        last -= 1
    cut = min((_indent(l) for l in lines[first:last + 1] if l.strip()), default=0)
    return "\n".join(l[cut:].rstrip() for l in lines[first:last + 1]), last - at + 1


MARKS = re.compile(r'^\s*(///?!?|/\*[*!]?|/\+\+?|\*/|\+/|\*(?!\S)|--|;;+|##?|""")\s?|\s*(\*/|\+/|""")\s*$')


def short(lines, at, most=8):
    """The same with only the head of a function, and the start of a long type. Returns (comment, code, whether there is more)."""
    text, own = source(lines, at)
    rows = text.split("\n")
    comment, body = rows[:-own], rows[-own:]
    depth, head = 0, []
    function = False
    for row in body[:12]:
        end = None
        for i, c in enumerate(row):
            if c == "{" and not depth:
                end = i
                break
            depth += (c in "([") - (c in ")]")
            function |= c == "("
        if end is not None:
            head += [row[:end].rstrip()] if row[:end].strip() else []
            break
        head.append(row.rstrip())
        if row.endswith("\\"):  # a macro
            head[-1] = row[:-1].rstrip()
            break
        if not depth and row.rstrip().endswith((":", ";")):
            break
    if len(body) > 1 and function and len(head) < len(body):
        return comment, head, True
    return (comment, body[:most - 2] + ["…"], True) if len(body) > most else (comment, body, False)


def summary(text):
    """The first sentence or line of a comment, or of a text as servers give them."""
    text = text if isinstance(text, str) else text.get("value", "") if isinstance(text, dict) else ""
    said = ""
    for line in re.sub(r"(?ms)^\s*(```+|~~~+).*?^\s*\1", "", text).split("\n"):
        line = MARKS.sub("", MARKS.sub("", line)).strip()
        if re.match(r"(From|provided by|In) [\"<`]", line) or re.match(r"([-*_])\1{2,}$|#+\s|@\w+\W*$|#\[", line):
            continue  # clangd says where it is from
        if not line and said:
            break
        said += (" " if said and line else "") + line
        if re.search(r"[.!?]$", line):
            break
    said = re.sub(r"\[([^\]]+)\]\([^)\s]*\)", r"\1", said)
    said = html.unescape(re.sub(r"(\*\*|`)(.+?)\1", r"\2", re.sub(r"\\([\\`*_{}\[\]()#+\-.!<>|~])", r"\1", said)))
    return re.split(r"(?<=[^.\d][.!?])\s+(?=[A-Z`])", said)[0]


def brief(view, given):
    """HTML of the code in a text as servers give them, and the first sentence after it."""
    parts = given if isinstance(given, list) else [given]
    text = "\n\n".join(p if isinstance(p, str) else "```%s\n%s\n```" % (p["language"], p["value"]) if "language" in p else p.get("value", "") for p in parts)
    fence = re.search(r"(?ms)^\s*(```+|~~~+).*?^\s*\1\s*$", text)
    said = html.escape(summary(text[fence.end():] if fence else text), False)
    return (markdown(view, fence.group()) if fence else "") + ("<p>%s</p>" % said if said else "")


# For the panels of the hook: lines of pieces [text, rrggbb or None, style]

BOLD, ITALIC, MARKED = 1, 2, 4


def runs(view, text, syntax=None):
    """Code in the colors of the view's color scheme."""
    panel = view.window().create_output_panel("stmod_code", True)
    settings = panel.settings()
    settings.set("color_scheme", view.settings().get("color_scheme"))
    if syntax or view.syntax():
        panel.assign_syntax(syntax or view.syntax())
    panel.run_command("append", {"characters": text})
    looks, out = {}, [[]]
    for span, scope in panel.extract_tokens_with_scopes(sublime.Region(0, panel.size())):
        if scope not in looks:
            style = view.style_for_scope(scope)
            looks[scope] = (style.get("foreground") or "#")[1:7] or None, (BOLD if style.get("bold") else 0) | (ITALIC if style.get("italic") else 0)
        for i, part in enumerate(panel.substr(span).split("\n")):
            if i:
                out.append([])
            if part and out[-1] and out[-1][-1][1:] == list(looks[scope]):
                out[-1][-1][0] += part
            elif part:
                out[-1].append([part, *looks[scope]])
    return out


def mark(lines, span):
    """The same with a part of the first line marked."""
    if not span or not lines:
        return lines
    out, at = [], 0
    for text, color, style in lines[0]:
        for a, b, more in ((0, span[0] - at, 0), (span[0] - at, span[1] - at, BOLD | MARKED), (span[1] - at, len(text), 0)):
            part = text[max(a, 0):max(b, 0)]
            if part:
                out.append([part, color, style | more])
        at += len(text)
    return [out] + lines[1:]


def wrap(lines, width):
    """Break long lines after a space."""
    out = []
    for line in lines:
        row, used = [], 0
        for text, color, style in line:
            for word in re.findall(r"\S*\s*", text):
                if used + len(word.rstrip()) > width and used:
                    out.append(row)
                    row, used = [["    ", None, 0]], 4
                if word:
                    if row and row[-1][1:] == [color, style]:
                        row[-1] = [row[-1][0] + word, color, style]
                    else:
                        row.append([word, color, style])
                    used += len(word)
        out.append(row)
    return out


def lines(view, given, width):
    """A text as servers give them, without its Markdown."""
    if not given:
        return []
    text = given if isinstance(given, str) else given.get("value", "")
    out, block, lang = [], None, ""
    for line in text.strip().replace("\r", "").split("\n"):
        fence = re.match(r"\s*(```+|~~~+)\s*([\w+#.-]*)", line)
        if fence:
            if block is not None:
                out += wrap(runs(view, "\n".join(block), _syntax(lang)), width)
                block = None
            else:
                block, lang = [], fence.group(2)
        elif block is not None:
            block.append(line)
        elif not line.strip():
            out += [[]] if out and out[-1] else []
        elif not re.match(r"\s*([-*_])\s*(\1\s*){2,}$", line):
            line = re.sub(r"\[([^\]]+)\]\(\S+?\)", r"\1", re.sub(r"^#+\s+", "", line.rstrip()))
            line = html.unescape(re.sub(r"(\*\*|`)(.+?)\1", r"\2", re.sub(r"\\([\\`*_{}\[\]()#+\-.!<>|~])", r"\1", line)))
            words, row = line.split(" "), ""
            for word in words:
                if row and len(row) + len(word) + 1 > width:
                    out.append([[row, None, 0]])
                    row = ""
                row += (" " if row else "") + word
            out.append([[row, None, 0]])
    while out and not out[-1]:
        out.pop()
    return out[:80]
