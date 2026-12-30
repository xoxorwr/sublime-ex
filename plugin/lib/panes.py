"""Splitting and closing panes with the layout API."""
import sublime


def group_at(layout, x, y):
    cols, rows = layout["cols"], layout["rows"]
    for i, (x0, y0, x1, y1) in enumerate(layout["cells"]):
        if cols[x0] <= x <= cols[x1] and rows[y0] <= y <= rows[y1]:
            return i
    return None


def split(layout, group, side):
    """Halve a cell. The new half is appended, so other groups keep their index."""
    axis = 0 if side in ("left", "right") else 1
    edges = list(layout["cols" if axis == 0 else "rows"])
    cells = [list(c) for c in layout["cells"]]
    lo, hi = cells[group][axis], cells[group][axis + 2]
    mid = (edges[lo] + edges[hi]) / 2
    k = next((i for i in range(lo + 1, hi) if abs(edges[i] - mid) < 1e-3), None)
    if k is None:
        k = next(i for i in range(lo + 1, hi + 1) if edges[i] > mid)
        edges.insert(k, mid)
        for c in cells:
            for j in (axis, axis + 2):
                c[j] += c[j] >= k
    new = list(cells[group])
    if side in ("left", "top"):
        new[axis + 2] = k
        cells[group][axis] = k
    else:
        new[axis] = k
        cells[group][axis + 2] = k
    cells.append(new)
    cols, rows = (edges, layout["rows"]) if axis == 0 else (layout["cols"], edges)
    return {"cols": list(cols), "rows": list(rows), "cells": cells}


def close(layout, group):
    """Remove a cell and let the neighbours along one full side fill it.

    Returns None if no side is made up of whole cells."""
    gone = layout["cells"][group]
    cells = [list(c) for i, c in enumerate(layout["cells"]) if i != group]
    for axis, near in ((0, True), (0, False), (1, True), (1, False)):
        lo, hi, other = axis, axis + 2, 1 - axis
        mine, theirs = (lo, hi) if near else (hi, lo)
        side = [c for c in cells if c[theirs] == gone[mine]
                and c[other] >= gone[other] and c[other + 2] <= gone[other + 2]]
        if side and sum(c[other + 2] - c[other] for c in side) == gone[other + 2] - gone[other]:
            for c in side:
                c[theirs] = gone[hi if near else lo]
            break
    else:
        return None
    out = {"cells": cells}
    for name, axis in (("cols", 0), ("rows", 1)):  # drop edges nothing uses
        used = sorted({c[j] for c in cells for j in (axis, axis + 2)})
        out[name] = [layout[name][i] for i in used]
        for c in cells:
            for j in (axis, axis + 2):
                c[j] = used.index(c[j])
    return out


def is_empty(window, group):
    """Sublime fills an emptied group with a blank transient sheet; a file preview is one too."""
    preview = window.transient_sheet_in_group(group)
    return not window.sheets_in_group(group) and (preview is None or preview.file_name() is None)


def close_empty_group(window, group):
    layout = close(window.layout(), group)
    if layout is None:
        return
    for i in range(group + 1, window.num_groups()):
        selected = window.selected_sheets_in_group(i)
        window.move_sheets_to_group(window.sheets_in_group(i), i - 1)
        window.select_sheets(selected)
    window.set_layout(layout)


def make_room(window, side, x, y):
    """The group at a position, or a new one on that side of it."""
    layout = window.layout()
    group = group_at(layout, x, y)
    if group is not None and side != "center":
        window.set_layout(split(layout, group, side))
        group = len(layout["cells"])
    return group


def drop(side, sx, sy, dx, dy):
    window = sublime.active_window()
    layout = window.layout()
    src, dst = group_at(layout, sx, sy), group_at(layout, dx, dy)
    if src is None or dst is None:
        return
    sheets = window.selected_sheets_in_group(src)
    if not sheets or (src == dst and (side == "center" or len(window.sheets_in_group(src)) == len(sheets))):
        return
    dst = make_room(window, side, dx, dy)
    window.move_sheets_to_group(sheets, dst)
    if is_empty(window, src):
        close_empty_group(window, src)
    window.select_sheets(sheets)


_grabbed = None  # (window, group) a tab is being dragged from


def grab(x, y):
    global _grabbed
    window = sublime.active_window()
    group = group_at(window.layout(), x, y)
    _grabbed = (window, group) if group is not None and window.sheets_in_group(group) else None


def released():
    """After a drop on a tab bar or outside the window: close the pane if it is now empty."""
    global _grabbed
    if not _grabbed:
        return
    (window, group), _grabbed = _grabbed, None
    if not window.is_valid() or not 1 < window.num_groups() > group:
        return
    if not is_empty(window, group):
        return
    active = window.active_sheet()
    close_empty_group(window, group)
    if active:
        window.select_sheets([active])


_closing = {}  # view id: (window, group, layout), between the two events
_emptied = []  # the same, for tabs that closed


def closing(view):
    window, sheet = view.window(), view.sheet()
    if not window or window.num_groups() < 2 or not sheet or sheet.is_transient() and not view.file_name():
        return  # the last case: the blank sheet of an empty group
    _closing[view.id()] = (window, window.get_sheet_index(sheet)[0], window.layout())


def closed(view):
    """Close the pane too if that was its last tab. Panes made empty on purpose stay."""
    where = _closing.pop(view.id(), None)
    if where:
        _emptied.append(where)
        sublime.set_timeout(_close_emptied, 10)  # once, after closing several


def _close_emptied():
    todo = sorted(_emptied, key=lambda e: -e[1])  # last pane first: the others keep their index
    _emptied.clear()
    windows = {w.id(): (w, layout) for w, _, layout in todo}
    for window, layout in windows.values():
        if not window.is_valid() or window.layout() != layout:
            continue  # another project, or already rearranged
        focus = window.active_group()
        for group in sorted({g for w, g, _ in todo if w == window}, reverse=True):
            if 0 <= group and window.num_groups() > 1 and is_empty(window, group):
                before = window.num_groups()
                close_empty_group(window, group)
                if window.num_groups() < before and focus >= group:
                    focus = max(0, focus - 1)
        window.focus_group(focus)
