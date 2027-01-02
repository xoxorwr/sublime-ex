#include "search.h"
#include "keys.h"
#include "drag.h"
#include "groups.h"
#include "ui.h"
#include <math.h>

enum { MAX_PANELS = 32, MIN_H = 90, GRIP = 4, DOCK_H = 40 };
enum { AT_NOTHING = -1, AT_CLOSE = 100, AT_NEW = 200, AT_HIDE, AT_GRID, AT_EDGE, AT_LINE }; // or the number of a tab

typedef struct { group *g; int at; } spot;
static const spot nowhere = { NULL, AT_NOTHING };

typedef struct {
    char *editor; void *win; // the window's content, and the window
    group *root, *g;         // g: the one last used
    int open, focused;
    int docking;             // the tab a terminal came from is closing, which moves that focus
    double height;
    rect r;                  // in the editor
    spot hot, held;          // what is under the mouse, and what was pressed
    double press_x, press_y; // on a tab
    int dragged;             // that tab was moved out of the bar
    spot aim;                // where a dragged terminal would go: a group and its side
} panel;
static panel panels[MAX_PANELS];

static panel *panel_of(char *editor) {
    for (int i = 0; i < MAX_PANELS; i++) if (panels[i].editor == editor) return &panels[i];
    return NULL;
}
static panel *panel_for(char *editor) { // when drawn: its window, which gives the place back, is known then
    panel *p = panel_of(editor), *empty = p ? NULL : panel_of(NULL);
    if (p) return p;
    group *g = empty ? calloc(1, sizeof *g) : NULL;
    if (!g) return NULL;
    *empty = (panel){ .editor = editor, .height = 260, .hot = nowhere, .held = nowhere, .aim = nowhere, .root = g, .g = g };
    return empty;
}
static panel *panel_in(void *win) {
    for (int i = 0; i < MAX_PANELS; i++) if (panels[i].editor && panels[i].win == win) return &panels[i];
    return NULL;
}

static void redraw(panel *p) {
    if (!p->win || !p->open) return;
    rect o = *bounds(p->editor);
    repaint_area(p->win, (rect){ p->r.l + o.l, p->r.t + o.t, p->r.r + o.l, p->r.b + o.t });
}
static void relayout(panel *p) {
    mark_layout(p->editor);
    if (p->win) repaint(p->win);
}

static int is(spot a, spot b) { return a.g == b.g && a.at == b.at; }
static int on_a_tab(spot s) { return s.at >= 0 && s.at < AT_CLOSE; }
static term *front(group *g) { return g && g->n ? g->tabs[g->active] : NULL; }
static term *current(panel *p) { return front(p->g); }
static int is_empty(panel *p) { return !p->root->a && !p->root->n; }

static void set_focus(panel *p, int on) {
    if (on) sidebar_blur();
    if (p->focused == on) return;
    p->focused = on;
    if (current(p)) term_focus(current(p), on);
    if (p->win) repaint(p->win); // cursors of terminals in tabs too
}

static void pick(panel *p, group *g, int tab) {
    term *old = current(p);
    p->g = g;
    g->active = tab;
    term *new = current(p);
    if (p->focused && old != new) {
        if (old) term_focus(old, 0);
        if (new) term_focus(new, 1);
    }
    redraw(p);
}

static void add_tab(panel *p, group *g, term *t) {
    g->tabs[g->n++] = t;
    pick(p, g, g->n - 1);
}

static void stop_drag(panel *p) {
    char none[80];
    if (p->dragged) drag_land(none, sizeof none);
    p->dragged = 0;
}

// Takes it out; a group without terminals goes away, and the panel closes with its last one.
static void remove_tab(panel *p, group *g, int i) {
    memmove(g->tabs + i, g->tabs + i + 1, (--g->n - i) * sizeof *g->tabs);
    if (g->active > i || g->active == g->n) g->active = g->active ? g->active - 1 : 0;
    if (p->held.g == g && on_a_tab(p->held) && p->held.at > i) p->held.at--;
    else if (p->held.g == g && (p->held.at == i || !g->n)) { stop_drag(p); p->held = nowhere; }
    if (p->aim.g == g) p->aim = nowhere;
    if (g->n) { redraw(p); return; }
    // The lines next to it go too.
    if (p->held.at == AT_LINE) p->held = nowhere;
    p->hot = nowhere;
    group *next = group_remove(&p->root, g);
    if (p->g == g) p->g = next;
    if (is_empty(p)) p->focused = p->open = 0;
    relayout(p);
}
static void close_tab(panel *p, group *g, int i) {
    term *t = g->tabs[i];
    int focused = p->focused && t == current(p);
    remove_tab(p, g, i);
    term_close(t);
    if (focused && p->focused && current(p)) term_focus(current(p), 1);
}

static void changed(void *arg) {
    panel *p = arg;
    for (group *g = group_first(p->root), *next; g; g = next) {
        next = group_next(g);
        for (int i = g->n - 1; i >= 0; i--) if (term_ended(g->tabs[i])) close_tab(p, g, i);
    }
    keys_free(p->win);
    redraw(p);
}

static void new_tab(panel *p, const char *dir) {
    if (p->g->n == MAX_TABS || !look.cell_w) return;
    term *t = term_new(dir, 80, 12, changed, p);
    if (!t) { ipc_send("error Could not start a shell"); return; }
    add_tab(p, p->g, t);
    if (p->open) group_place(p->root, p->r);
}

static double min_height(panel *p) { return fmax(group_min(p->root, 0), MIN_H); }

// Layout: the panel takes the bottom of the space Sublime gives to the panes.
static ctl_layout_fn *orig_layout;
static void editor_layout(void *editor) {
    orig_layout(editor);
    panel *p = panel_of(editor);
    char *panes = editor_panes(editor);
    if (!p || !p->open || !is_control(panes)) return;
    rect r = *bounds(panes);
    double h = fmin(fmax(p->height, min_height(p)), fmax(r.b - r.t - 80, 0));
    p->r = (rect){ r.l, r.b - h, r.r, r.b };
    r.b -= h;
    set_bounds(panes, r);
    group_place(p->root, p->r);
}

static int has_hide(panel *p, group *g) { return g->r.t == p->r.t && g->r.r == p->r.r; }
static rect part(group *g, int what) { // where a thing in its bar is
    double y = g->r.t + 1, x = g->r.l + 4, w = g->n ? fmin(150, floor(fmax(g->r.r - g->r.l - 80, 0) / g->n)) : 0;
    if (what < AT_CLOSE) return (rect){ x + what * w, y, x + (what + 1) * w, y + BAR_H - 2 };
    if (what < AT_NEW) { x += (what - AT_CLOSE + 1) * w - 22; return (rect){ x, y + 5, x + 18, y + 23 }; }
    x = what == AT_NEW ? x + g->n * w + 4 : g->r.r - 28;
    return (rect){ x, y + 3, x + 22, y + 25 };
}
static int has_close(rect tab) { return tab.r - tab.l >= 60; } // else a click on the tab would close it

static group *line_at(group *g, double x, double y) {
    if (!g->a) return NULL;
    rect r = group_line(g);
    if (g->across) { r.l -= GRIP; r.r += GRIP; } else { r.t -= GRIP; r.b += GRIP; }
    if (inside(r, x, y)) return g;
    group *in = line_at(g->a, x, y);
    return in ? in : line_at(g->b, x, y);
}
static group *group_at(panel *p, double x, double y) {
    for (group *g = group_first(p->root); g; g = group_next(g)) if (inside(g->r, x, y)) return g;
    return NULL;
}

static spot what_is_at(panel *p, double x, double y) {
    if (!p->open || !inside((rect){ p->r.l, p->r.t - GRIP, p->r.r, p->r.b }, x, y)) return nowhere;
    if (y < p->r.t + GRIP) return (spot){ p->root, AT_EDGE };
    group *g = line_at(p->root, x, y);
    if (g) return (spot){ g, AT_LINE };
    if (!(g = group_at(p, x, y))) return nowhere;
    if (y >= g->r.t + BAR_H) return (spot){ g, AT_GRID };
    if (inside(part(g, AT_NEW), x, y)) return (spot){ g, AT_NEW };
    if (has_hide(p, g) && inside(part(g, AT_HIDE), x, y)) return (spot){ g, AT_HIDE };
    for (int i = 0; i < g->n; i++) if (inside(part(g, i), x, y)) return (spot){ g, has_close(part(g, i)) && inside(part(g, AT_CLOSE + i), x, y) ? AT_CLOSE + i : i };
    return nowhere;
}

static void small_icon(void *ctx, int id, rect r, int hot, const palette *c) {
    if (hot) fill(ctx, r, c->row);
    icon(ctx, id, (r.l + r.r - ICON_SIZE) / 2, (r.t + r.b - ICON_SIZE) / 2, hot ? c->fg : c->dim);
}

static void draw_group(panel *p, group *g, void *ctx, const skin *k) {
    int hot = p->hot.g == g ? p->hot.at : AT_NOTHING, focused = p->focused && g == p->g;
    const palette *c = &k->c;
    void *f = k->font;
    for (int i = 0; i < g->n && f; i++) {
        rect r = part(g, i);
        int over = hot == i || hot == AT_CLOSE + i;
        double x = r.l + (has_close(r) ? 12 : 4), dot = g->tabs[i]->icon ? 14 : 0;
        char *name = ui_shorten(f, g->tabs[i]->name, r.r - x - (has_close(r) ? 26 : 4) - dot);
        if (over && i != g->active) fill(ctx, r, c->hover);
        if (dot) icon(ctx, g->tabs[i]->icon, x - 4, (r.t + r.b - ICON_SIZE) / 2, g->tabs[i]->icon_color);
        text(ctx, f, name, x + dot, floor((r.t + r.b - shape(f, "Ag")->h) / 2), i == g->active ? c->fg : c->dim);
        if (i == g->active) fill(ctx, (rect){ r.l + (has_close(r) ? 8 : 4), r.b - 2, r.r - 4, r.b }, focused ? c->accent : c->border);
        if (has_close(r) && (over || i == g->active)) small_icon(ctx, ICON_CLOSE, part(g, AT_CLOSE + i), hot == AT_CLOSE + i, c);
    }
    small_icon(ctx, ICON_PLUS, part(g, AT_NEW), hot == AT_NEW, c);
    if (has_hide(p, g)) small_icon(ctx, ICON_DOWN, part(g, AT_HIDE), hot == AT_HIDE, c);
    if (front(g)) view_draw(front(g), ctx, group_grid(g), focused);
}
static void draw_lines(panel *p, group *g, void *ctx, const palette *c) {
    if (!g->a) return;
    spot s = { g, AT_LINE };
    draw_lines(p, g->a, ctx, c);
    draw_lines(p, g->b, ctx, c);
    fill(ctx, group_line(g), is(p->held, s) || (p->held.at == AT_NOTHING && is(p->hot, s)) ? c->accent : c->border);
}

static ctl_draw_fn *orig_draw;
static void editor_draw(void *editor, void *ctx, void *rects, int n, rect area) {
    orig_draw(editor, ctx, rects, n, area);
    panel *p = panel_for(editor);
    if (!p) return;
    p->win = cur_win;
    if (!p->open || !look.cell_w || p->r.b <= p->r.t) return;
    skin k = ui_skin(p->win, editor);
    palette c = k.c;
    fill(ctx, p->r, c.bg);
    group_place(p->root, p->r); // the font may have changed
    for (group *g = group_first(p->root); g; g = group_next(g)) draw_group(p, g, ctx, &k);
    draw_lines(p, p->root, ctx, &c);
    fill(ctx, (rect){ p->r.l, p->r.t, p->r.r, p->r.t + 1 }, p->held.at == AT_EDGE || p->hot.at == AT_EDGE ? c.accent : c.border);
}

static int on_key(panel *p, event *e) {
    key_event k = event_key(e);
    if (sidebar_has_focus()) { set_focus(p, 0); return -1; }
    if (!current(p)) return -1;
    if (event_type(e) == EV_KEY && k.pressed && (k.mods & (M_CTRL | M_SHIFT | M_ALT)) == M_CTRL && (k.key == K_PAGE_UP || k.key == K_PAGE_DOWN)) {
        pick(p, p->g, (p->g->active + (k.key == K_PAGE_UP ? p->g->n - 1 : 1)) % p->g->n);
        return 1;
    }
    int res = view_key(current(p), e);
    redraw(p);
    return res;
}

// Where in the panel a terminal dropped at x, y would go, and the space it would get.
static int aim(panel *p, double x, double y, rect *out) {
    group *g = group_at(p, x, y), *from = p->dragged ? p->held.g : NULL;
    p->aim = nowhere;
    if (!g) return 0;
    *out = group_grid(g);
    int side = y < g->r.t + BAR_H ? ZONE_CENTER : drag_zone(*out, x, y, out);
    if (g == from && (side == ZONE_CENTER || g->n == 1)) return 0; // it is there already
    if (side == ZONE_CENTER && g->n == MAX_TABS) return 0;
    p->aim = (spot){ g, side };
    return 1;
}
static group *aimed(panel *p) { // makes the split if there is to be one
    group *g = p->aim.g;
    if (g && p->aim.at != ZONE_CENTER) g = group_split(&p->root, g, p->aim.at);
    p->aim = nowhere;
    return g;
}

// Dragging a tab moves it along its bar, to another place in the panel, or out into the editor.
static void drag_tab(panel *p, event *e, double x, double y, spot at) {
    mouse_event m = event_mouse(e);
    group *g = p->held.g;
    if (!p->dragged && fabs(x - p->press_x) + fabs(y - p->press_y) < 8) return;
    if (inside((rect){ g->r.l, g->r.t, g->r.r, g->r.t + BAR_H }, x, y)) {
        stop_drag(p);
        p->aim = nowhere;
        int i = at.g != g ? AT_NOTHING : at.at >= AT_CLOSE && at.at < AT_NEW ? at.at - AT_CLOSE : at.at;
        if (i < 0 || i >= g->n || i == p->held.at) return;
        term *t = g->tabs[p->held.at];
        g->tabs[p->held.at] = g->tabs[i];
        g->tabs[g->active = p->held.at = i] = t;
        redraw(p);
        return;
    }
    p->dragged = 1;
    rect o = *bounds(p->editor), r;
    int in = aim(p, x, y, &r);
    r = (rect){ r.l + o.l, r.t + o.t, r.r + o.l, r.b + o.t };
    drag_carry(p->win, m.x, m.y, ui_skin(p->win, p->editor), g->tabs[p->held.at]->name, in ? &r : NULL);
}
static void drop_tab(panel *p, spot from) {
    char where[80];
    term *t = from.g->tabs[from.at];
    int out = drag_land(where, sizeof where);
    group *to = aimed(p);
    if (to) {
        add_tab(p, to, t);
        remove_tab(p, from.g, from.at);
        relayout(p);
    } else if (out && tab_open(p->win, t, where)) {
        set_focus(p, 0);
        remove_tab(p, from.g, from.at);
    }
}

int panel_is_docking(void *win) {
    panel *p = panel_in(win);
    return p && p->docking;
}

void panel_blur(void *win) {
    panel *p = panel_in(win);
    if (p) set_focus(p, 0);
}

int panel_has_focus(void *win) {
    panel *p = panel_in(win);
    return p && p->open && p->focused;
}

int panel_take(void *win, term *t, int docking) {
    panel *p = panel_in(win);
    group *g = p && docking ? aimed(p) : NULL;
    if (p && !g) g = p->g;
    if (!g || g->n == MAX_TABS) return 0;
    t->changed = changed;
    t->panel = p;
    add_tab(p, g, t);
    p->open = 1;
    p->docking |= docking;
    set_focus(p, 1);
    relayout(p);
    return 1;
}

int panel_show(void *win, term *t) {
    panel *p = panel_in(win);
    for (int i = 0; t->changed && i < MAX_PANELS; i++) {
        if (!panels[i].editor) continue;
        for (group *g = group_first(panels[i].root); g; g = group_next(g))
            for (int k = 0; k < g->n; k++) if (g->tabs[k] == t) { p = &panels[i]; pick(p, g, k); goto shown; }
    }
    if (t->changed) return 1; // in a tab of the editor
    if (!p || p->g->n == MAX_TABS || !look.cell_w) return 0;
    t->changed = changed;
    t->panel = p;
    add_tab(p, p->g, t);
    if (p->open) group_place(p->root, p->r);
shown:
    if (!p->open) { p->open = 1; relayout(p); }
    return 1;
}

// The panel, or when it is closed the bottom of the editor.
int panel_landing(void *win, double x, double y, rect *out) {
    panel *p = panel_in(win);
    if (!p) return 0;
    p->aim = nowhere;
    if (!is_control(editor_panes(p->editor))) return 0;
    rect r = place(editor_panes(p->editor)), o = *bounds(p->editor);
    double end = place(p->editor).b; // the status bar too, it is easy to end up there
    if (p->open) {
        if (x < r.l || x >= r.r || y < r.b || y >= end) return 0;
        if (!aim(p, x - o.l, fmin(y - o.t, p->r.b - 1), out)) return 0;
        *out = (rect){ out->l + o.l, out->t + o.t, out->r + o.l, out->b + o.t };
        return 1;
    }
    *out = r;
    out->t = r.b - fmin(p->height, r.b - r.t);
    return x >= r.l && x < r.r && y >= r.b - DOCK_H && y < end;
}

static void drop_all(group *g) {
    if (g->a) { drop_all(g->a); drop_all(g->b); }
    while (g->n) term_close(g->tabs[--g->n]);
    free(g);
}

int panel_event(void *win, event *e) {
    int type = event_type(e);
    panel *p = panel_in(win);
    if (!p) return -1;
    if (type == EV_CLOSED) {
        drop_all(p->root);
        memset(p, 0, sizeof *p);
        return -1;
    }
    if (type == EV_KEY || type == EV_TEXT) return p->focused && p->open ? on_key(p, e) : -1;
    if (!p->open || (type != EV_BUTTON && type != EV_MOTION && type != EV_WHEEL)) return -1;
    mouse_event m = event_mouse(e);
    rect o = *bounds(p->editor);
    double x = m.x - o.l, y = m.y - o.t;
    spot at = what_is_at(p, x, y), held = p->held;
    if (held.at == AT_NOTHING && at.at != AT_NOTHING && covered(p->editor, m.x, m.y)) at = nowhere;
    if (type == EV_WHEEL) {
        if (at.at == AT_NOTHING) return -1;
        group *g = group_at(p, x, y);
        if (front(g)) view_mouse(front(g), e, group_grid(g), x, y);
        redraw(p);
        return 1;
    }
    if (type == EV_MOTION) {
        int show = !is(at, p->hot);
        spot line = held.at != AT_NOTHING ? held : drag_busy() ? nowhere : at;
        p->hot = at;
        if (held.at == AT_EDGE) {
            double h = fmax(p->r.b - y, min_height(p));
            if (h != p->height) { p->height = h; relayout(p); }
        }
        if (held.at == AT_LINE) { group_drag_line(held.g, x, y); group_place(p->root, p->r); show = 1; }
        if (on_a_tab(held)) drag_tab(p, e, x, y, at);
        for (group *g = group_first(p->root); g; g = group_next(g))
            if (front(g) && (held.at == AT_NOTHING || (held.at == AT_GRID && held.g == g))) show |= view_mouse(front(g), e, group_grid(g), x, y);
        if (show) redraw(p);
        if (line.at != AT_EDGE && line.at != AT_LINE) { host_cursor(win, CURSOR_OWN); return held.at != AT_NOTHING ? 1 : -1; }
        // Sublime repeats the last position it saw after a layout, so it has to see this one.
        int res = event_pass(win, e);
        host_cursor(win, line.at == AT_LINE && line.g->across ? CURSOR_COL_RESIZE : CURSOR_ROW_RESIZE); // it has just set its own
        return res;
    }
    if (!m.pressed) {
        if (held.at == AT_NOTHING) return -1;
        p->held = nowhere;
        if (held.at == AT_GRID && front(held.g)) view_mouse(front(held.g), e, group_grid(held.g), x, y);
        if (p->dragged) { p->dragged = 0; drop_tab(p, held); }
        redraw(p);
        return 1;
    }
    if (at.at == AT_NOTHING && !inside(p->r, x, y)) { set_focus(p, 0); return -1; }
    if (at.at == AT_NOTHING && covered(p->editor, m.x, m.y)) return -1;
    if (held.at != AT_NOTHING) return 1; // another button
    group *g = group_at(p, x, y);
    if (g && at.at != AT_EDGE && at.at != AT_LINE && at.at != AT_HIDE) pick(p, g, g->active);
    set_focus(p, 1);
    p->press_x = x;
    p->press_y = y;
    if (at.at == AT_GRID && front(at.g)) { p->held = at; view_mouse(front(at.g), e, group_grid(at.g), x, y); }
    else if (m.button == B_MIDDLE && on_a_tab(at)) close_tab(p, at.g, at.at);
    else if (m.button != B_LEFT) return 1;
    else if (at.at == AT_EDGE || at.at == AT_LINE) p->held = at;
    else if (at.at == AT_NEW) ipc_send("terminal");
    else if (at.at == AT_HIDE) { set_focus(p, 0); p->open = 0; relayout(p); }
    else if (at.at >= AT_CLOSE && at.at < AT_NEW) close_tab(p, at.g, at.at - AT_CLOSE);
    else if (on_a_tab(at)) { p->held = at; pick(p, at.g, at.at); }
    redraw(p);
    return 1;
}

enum { SWITCH, HIDE, NEW };
static void show(char *dir, int how) {
    panel *p = panel_in(active_win);
    if (p && p->open && how == HIDE) { set_focus(p, 0); p->open = 0; relayout(p); }
    else if (p && p->open && how == SWITCH && p->focused) set_focus(p, 0);
    else if (p) {
        int was_open = p->open;
        if (how == NEW || is_empty(p)) new_tab(p, dir);
        p->open = !is_empty(p);
        if (p->open) set_focus(p, 1);
        if (was_open) redraw(p); else relayout(p);
    }
    keys_settle(active_win);
}
static int do_switch(void *dir) { show(dir, SWITCH); return 0; }
static int do_hide(void *dir) { show(dir, HIDE); return 0; }
static int do_new(void *dir) { show(dir, NEW); return 0; }

static int do_restyle(void *msg) {
    if (look_set(msg)) terms_restyle();
    return 0;
}
static int do_docked(void *unused) {
    (void)unused;
    for (int i = 0; i < MAX_PANELS; i++) {
        panel *p = &panels[i];
        if (p->docking) keys_settle(p->win);
        p->docking = 0;
    }
    return 0;
}
static int do_closed(void *id) { tab_closed(atoi(id)); return 0; }

// "K": tabs whose terminals went to the panel are closed. "E id": someone closed that tab. "P dir": from the file to the panel, or back. "H dir": show or hide it. "N dir": another terminal. "T ...": colors and font, see look_set.
int panel_message(char *m) {
    int (*fn)(void *) = *m == 'P' ? do_switch : *m == 'H' ? do_hide : *m == 'N' ? do_new : *m == 'T' ? do_restyle : *m == 'K' ? do_docked : *m == 'E' ? do_closed : NULL;
    if (fn && m[1]) post(fn, m + 2);
    return fn != NULL;
}

int panel_install(void) { return host_hook_editor(editor_draw, &orig_draw, editor_layout, &orig_layout); }
