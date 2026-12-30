"""Preserve case when replacing; the same rules as src/core/keep_case.c."""


def _like(match, to):
    letters = [c for c in match if c.isascii() and c.isalpha()]
    if not letters or not to:
        return to
    if not any(c.islower() for c in letters):
        to = to.upper()
    elif not any(c.isupper() for c in letters):
        to = to.lower()
    if match[0].isupper():
        return to[0].upper() + to[1:]
    return to[0].lower() + to[1:] if match[0].islower() else to


def keep_case(match, to):
    for sep, other in ("-_", "_-"):
        if sep in match and other not in match and match.count(sep) == to.count(sep):
            return sep.join(map(_like, match.split(sep), to.split(sep)))
    return _like(match, to)
