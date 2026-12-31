#include "drag.h"
#include "keys.h"
#include "history.h"
#include "os.h"
#include "panes.h"
#include "search.h"
#include "term.h"
#include "widget.h"

enum { MAX_WIDGETS = 128 };
static widget widgets[MAX_WIDGETS];
static history past[2]; // of all views

static widget *widget_of(void *sheet) {
    for (int i = 0; sheet && i < MAX_WIDGETS; i++) if (widgets[i].sheet == sheet) return &widgets[i];
    return NULL;
}
static widget *widget_with(int id) {
    for (int i = 0; i < MAX_WIDGETS; i++) if (widgets[i].sheet && widgets[i].id == id) return &widgets[i];
    return NULL;
}

static void redraw(widget *w) {
    pane *p;
    char *box = sheet_box(w->sheet, &p);
    if (box) repaint_area(p->win, place(box));
}
static void redraw_all(void) { for (int i = 0; i < MAX_WIDGETS; i++) if (widgets[i].open) redraw(&widgets[i]); }

static void ask(widget *w, const char *what) {
    ipc_send("find %d %s %d %d %d\n%s\n%s", w->id, what, w->options,
             (int)(w->r.r - w->r.l) + 12, (int)(w->r.b - w->r.t + 4), w->f[W_QUERY].s, w->f[W_REPLACE].s);
}

static void edited(field *f) {
    for (int i = 0; i < MAX_WIDGETS; i++) {
        widget *w = &widgets[i];
        if (!w->open || (f != &w->f[0] && f != &w->f[1])) continue;
        history_leave(&past[f - w->f]);
        if (f == w->f) ask(w, "type");
        redraw(w);
    }
}

static void keep(widget *w) { for (int i = 0; i < 2; i++) history_keep(&past[i], w->f[i].s); }

static void close_it(widget *w) {
    keep(w);
    w->open = 0;
    w->focus = -1;
    ask(w, "close");
    redraw(w);
}

static void *view_with_focus(void *win) { // its sheet
    char *c = host_focus(win);
    return is_sheet_text(c) && text_box(c) ? box_sheet(text_box(c)) : NULL;
}

// The keys go to the view it is over, and nothing else of ours has them.
static int gets_keys(widget *w, void *win) {
    return view_with_focus(win) == w->sheet && !panel_has_focus(win) && !sidebar_has_focus();
}

static void focus(widget *w, int i) {
    sidebar_blur();
    panel_blur(w->win);
    keys_free(w->win);
    if (!gets_keys(w, w->win)) ask(w, "focus");
    w->focus = i;
}

static void act(widget *w, int id) {
    if (id >= A_OPTION && id <= A_OPTION + W_WITHIN) {
        w->options ^= id - A_OPTION;
        ask(w, id == A_OPTION + W_WITHIN && w->options & W_WITHIN ? "within" : "type");
        return;
    }
    switch (id) {
    case A_EXPAND: w->replacing ^= 1; if (!w->replacing && w->focus == W_REPLACE) w->focus = W_QUERY; break;
    case A_PREVIOUS: keep(w); ask(w, "previous"); break;
    case A_NEXT: keep(w); ask(w, "next"); break;
    case A_REPLACE_ONE: keep(w); ask(w, "one"); break;
    case A_REPLACE_EACH: keep(w); ask(w, "all"); break;
    case A_CLOSE: close_it(w); break;
    }
}

static int on_key(widget *w, event *e) {
    key_event k = event_key(e);
    int ctrl = k.mods & M_CTRL, alt = k.mods & M_ALT, shift = k.mods & M_SHIFT;
    field *f = &w->f[w->focus];
    if (event_type(e) == EV_KEY && k.pressed) {
        int enter = k.key == K_ENTER || k.key == K_PAD_ENTER;
        if (enter && ctrl && alt) { if (w->replacing) act(w, A_REPLACE_EACH); return 1; }
        if (enter && alt) { keep(w); ask(w, "select"); w->focus = -1; return 1; }
        if (enter && !ctrl) { act(w, w->focus == W_REPLACE ? A_REPLACE_ONE : shift ? A_PREVIOUS : A_NEXT); return 1; }
        if (k.key == K_F1 + 2 && !ctrl && !alt) { act(w, shift ? A_PREVIOUS : A_NEXT); return 1; }
        if (alt && !ctrl) { // same letters as VS Code
            int o = k.key == 'c' ? W_CASE : k.key == 'w' ? W_WORD : k.key == 'r' ? W_REGEX : k.key == 'l' ? W_WITHIN :
                    k.key == 'p' && w->replacing ? W_KEEP_CASE : 0;
            if (!o) return -1;
            act(w, A_OPTION + o);
            return 1;
        }
        if (!ctrl) switch (k.key) {
        case K_ESCAPE: close_it(w); return 1;
        case K_TAB: case 9:
            if (w->replacing) w->focus ^= 1;
            field_select_all(&w->f[w->focus]);
            return 1;
        case K_UP: case K_DOWN: {
            const char *s = history_move(&past[w->focus], f->s, k.key == K_UP ? -1 : 1);
            if (s) { field_set(f, s); if (f == w->f) ask(w, "type"); }
            return 1;
        }
        }
    }
    return field_key(f, e, edited);
}

static void fit(widget *w, char *box) {
    for (char *c = child(box); is_control(c); c = sibling(c)) if (is_sheet_text(child(c))) widget_place(w, bounds(c)->l, bounds(c)->r);
}

static ctl_draw_fn *orig_draw;
static void box_draw(void *box, void *ctx, void *rects, int n, rect area) {
    orig_draw(box, ctx, rects, n, area);
    widget *w = widget_of(box_sheet(box));
    if (!w || !w->open) return;
    w->win = cur_win;
    fit(w, box);
    widget_draw(w, ctx, box, gets_keys(w, cur_win));
}

int widget_event(void *win, event *e) {
    static widget *held;     // the mouse went down on it
    static int outside, was; // it went down elsewhere; its cursor is showing
    int type = event_type(e);
    if (type == EV_KEY || type == EV_TEXT) {
        for (int i = 0; i < MAX_WIDGETS; i++) {
            widget *w = &widgets[i];
            if (!w->open || w->win != win || w->focus < 0) continue;
            if (!gets_keys(w, win)) {
                // In another tab it is over; the palette gives the keys back when it closes.
                if (view_with_focus(win) && view_with_focus(win) != w->sheet) { w->focus = -1; redraw(w); }
                continue;
            }
            int res = on_key(w, e);
            redraw(w);
            return res;
        }
        return -1;
    }
    if (type != EV_BUTTON && type != EV_MOTION) return -1;
    mouse_event m = event_mouse(e);
    widget *at = NULL;
    for (int i = 0; i < MAX_WIDGETS; i++) {
        widget *w = &widgets[i];
        if (!w->open || w->win != win) continue;
        pane *p;
        char *box = sheet_box(w->sheet, &p);
        if (!box) continue;
        rect o = place(box);
        double x = m.x - o.l, y = m.y - o.t;
        int in = inside(w->r, x, y) && !outside && !drag_busy() && !covered(box, m.x, m.y);
        if (held == w && type == EV_MOTION) { if (field_drag(x)) redraw(w); return 1; }
        if (type == EV_MOTION && ui_move(&w->ui, in ? x : -1, in ? y : -1)) redraw(w);
        if (type == EV_BUTTON && m.pressed) {
            if (!in) { if (w->focus >= 0) { w->focus = -1; redraw(w); } continue; }
            int id = ui_at(&w->ui, x, y);
            ui_press(&w->ui);
            held = w;
            if (m.button != B_LEFT) return 1;
            if (id == A_FIELDS || id == A_FIELDS + W_REPLACE) {
                field_press(&w->f[id], x, m.mods & M_SHIFT && w->focus == id);
                focus(w, id);
            } else act(w, id);
            redraw(w);
            return 1;
        }
        if (in) at = w;
    }
    if (type == EV_BUTTON && m.pressed) { outside = 1; return -1; }
    if (type == EV_BUTTON) {
        outside = 0;
        if (!held) return -1;
        held = NULL;
        field_release();
        return 1;
    }
    if (at) {
        int id = ui_at(&at->ui, at->ui.mx, at->ui.my);
        host_cursor(win, id == A_FIELDS || id == A_FIELDS + W_REPLACE ? CURSOR_TEXT : CURSOR_ARROW);
        was = 1;
        return 1;
    }
    if (was) { was = 0; host_cursor(win, CURSOR_OWN); }
    return -1;
}

// Messages. The view to open it in is the one that has the focus.
typedef struct { int id; char how; char text[256]; } request_open;
static request_open asked;
static int tries;

static int do_open(void *unused) {
    (void)unused;
    if (active_win) { sidebar_blur(); panel_blur(active_win); keys_free(active_win); }
    void *sheet = active_win ? view_with_focus(active_win) : NULL;
    if (!sheet) { if (tries-- > 0) after(30, do_open); return 0; } // an overlay is still closing
    widget *w = widget_of(sheet);
    for (int i = 0; !w && i < MAX_WIDGETS; i++) if (!widgets[i].sheet) w = &widgets[i];
    for (int i = 0; !w && i < MAX_WIDGETS; i++) if (!widgets[i].open) *(w = &widgets[i]) = (widget){ 0 }; // all taken: one that is closed
    if (!w) return 0;
    if (!w->sheet) *w = (widget){ .sheet = sheet, .focus = -1, .ui = { .hot = -1, .mx = -1, .my = -1, .repaint = redraw_all } };
    w->win = active_win;
    w->id = asked.id;
    if (!w->open) w->options &= ~W_WITHIN;
    w->open = 1;
    if (asked.how == 'r') w->replacing = 1;
    if (*asked.text && !(w->focus >= 0 && gets_keys(w, w->win))) field_set(w->f, asked.text); // not over what is being typed
    w->drop = 0;
    fit(w, text_box(host_focus(active_win)));
    focus(w, asked.how == 'r' && w->f[W_QUERY].len ? W_REPLACE : W_QUERY);
    field_select_all(&w->f[w->focus]);
    ask(w, "open");
    redraw(w);
    return 0;
}

static int on_message(void *msg) {
    int id, total, at, drop, within;
    char how;
    widget *w;
    if (sscanf(msg, "V %d %c", &id, &how) == 2) {
        char *text = strchr(msg, '\n');
        w = widget_with(id);
        if (how == 'c') { if (w && w->open) close_it(w); }
        else {
            asked = (request_open){ .id = id, .how = how };
            snprintf(asked.text, sizeof asked.text, "%s", text ? text + 1 : "");
            tries = 10;
            do_open(NULL);
        }
    } else if (sscanf(msg, "S %d %d %d %d %d", &id, &total, &at, &drop, &within) == 5 && (w = widget_with(id))) {
        w->total = total;
        w->at = at;
        w->drop = drop;
        w->options = (w->options & ~W_WITHIN) | (within ? W_WITHIN : 0);
        if (w->open) redraw(w);
    }
    return 0;
}

// "V id f" or "V id r", then a line with the text to look for, if any: show it to find or
// replace. "V id c": close it. "S id total at drop within": what was found.
int widget_message(char *m) {
    if (*m != 'V' && *m != 'S') return 0;
    post(on_message, m);
    return 1;
}

static void gone(void *sheet) {
    widget *w = widget_of(sheet);
    if (!w) return;
    field_release();
    memset(w, 0, sizeof *w);
}

int widget_install(void) { return host_hook_sheet_draw(box_draw, &orig_draw) || host_on_sheet_gone(gone); }
