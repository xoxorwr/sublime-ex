// A terminal on screen, the same in the panel and in a tab: grid, scrollbar, input.
#include "palette.h"
#include "problems.h"
#include "run.h"
#include "search.h"
#include "term.h"
#include <math.h>

enum { PAD = 8, TOP = 2, SCROLL_W = 12, MIN_COLS = 10, MIN_ROWS = 2 };
enum { ON_NOTHING, ON_GRID, ON_SCROLL };

void view_min(double *w, double *h) {
    *w = PAD + SCROLL_W + MIN_COLS * ceil(look.cell_w);
    *h = 2 * TOP + MIN_ROWS * ceil(look.cell_h);
}

// In less space than MIN_COLS it is cut off: bash garbles its prompt when that fills a line.
void view_fit(term *t, double w, double h) {
    if (!look.cell_w || w <= 0 || h <= 0) return;
    int cols = fmax(MIN_COLS, floor((w - PAD - SCROLL_W) / look.cell_w)), rows = fmax(1, floor((h - 2 * TOP) / look.cell_h));
    if (t->cols != cols || t->rows_n != rows) term_resize(t, cols, rows);
}

static struct { term *t; int x, y, ctrl; } under; // the cell under the mouse

void view_watch(event *e) {
    int type = event_type(e), ctrl = (mods_held & M_CTRL) != 0;
    term *t = under.t;
    if (type == EV_MOTION) under.t = NULL; // view_mouse sets it again
    if (t && (type == EV_MOTION ? ctrl || under.ctrl : ctrl != under.ctrl)) t->changed(t->panel);
    under.ctrl = ctrl;
}
void view_forget(term *t) { if (under.t == t) under.t = NULL; }

static void draw_link(term *t, void *ctx, rect r) {
    span s;
    if (t != under.t || !under.ctrl || !term_link_at(t, under.x, under.y, &s)) return;
    for (int y = s.y0; y <= s.y1; y++) {
        double b = r.t + (y + 1) * look.cell_h - 2;
        int from = y == s.y0 ? s.x0 : 0, to = y == s.y1 ? s.x1 : t->cols - 1;
        if (b + 1 <= r.b) fill(ctx, (rect){ r.l + from * look.cell_w, b, fmin(r.l + (to + 1) * look.cell_w, r.r), b + 1 }, look.fg);
    }
}

static int thumb(term *t, rect r, rect *out) {
    GhosttyTerminalScrollbar b = term_scrollbar(t);
    if (b.total <= b.len) return 0;
    double h = r.b - r.t, size = fmax(24, h * b.len / b.total);
    double y = r.t + (h - size) * b.offset / (b.total - b.len);
    *out = (rect){ r.r - 9, y, r.r - 3, y + size };
    return 1;
}
static void drag_thumb(term *t, rect r, double y) {
    rect b;
    if (!thumb(t, r, &b)) return;
    GhosttyTerminalScrollbar s = term_scrollbar(t);
    double room = r.b - r.t - (b.b - b.t), at = room > 0 ? (y - t->grab - r.t) / room : 0;
    term_scroll_to(t, fmin(fmax(at, 0), 1) * (s.total - s.len) + 0.5);
}

void view_draw(term *t, void *ctx, rect r, int focused) {
    palette c = palette_make(look.bg, look.fg);
    rect b;
    fill(ctx, r, look.bg);
    term_draw(t, ctx, (rect){ r.l + PAD, r.t + TOP, r.r, r.b }, focused);
    draw_link(t, ctx, (rect){ r.l + PAD, r.t + TOP, r.r, r.b });
    if (thumb(t, r, &b)) fill(ctx, b, t->held == ON_SCROLL || t->hot == ON_SCROLL ? mix(c.thumb, c.fg, 0.3) : c.thumb);
}

int view_mouse(term *t, event *e, rect r, double x, double y) {
    int type = event_type(e), in = inside(r, x, y), at = !in ? ON_NOTHING : x >= r.r - SCROLL_W ? ON_SCROLL : ON_GRID;
    mouse_event m = event_mouse(e);
    m.x = x - r.l - PAD;
    m.y = y - r.t - TOP;
    if (type == EV_WHEEL) { term_wheel(t, event_wheel(e) * 3, m); return 1; }
    if (type == EV_MOTION) {
        int show = t->held || (at == ON_SCROLL) != (t->hot == ON_SCROLL);
        t->hot = at;
        if (at == ON_GRID && !t->held) {
            under.t = t;
            under.x = floor(m.x / look.cell_w);
            under.y = floor(m.y / look.cell_h);
            show |= under.ctrl;
        }
        if (t->held == ON_SCROLL) drag_thumb(t, r, y);
        if (t->held == ON_GRID || (!t->held && at == ON_GRID)) term_motion(t, m);
        return show;
    }
    if (!m.pressed) {
        if (t->held == ON_GRID) term_release(t, m);
        t->held = ON_NOTHING;
        return 1;
    }
    if (at == ON_GRID) {
        if (m.button == B_LEFT && m.mods & M_CTRL && term_open_link(t, floor(m.x / look.cell_w), floor(m.y / look.cell_h))) return 1;
        t->held = at;
        term_press(t, m);
    } else if (at == ON_SCROLL && m.button == B_LEFT) {
        rect b;
        t->held = at;
        t->grab = !thumb(t, r, &b) ? 0 : y >= b.t && y < b.b ? y - b.t : (b.b - b.t) / 2;
        drag_thumb(t, r, y);
    }
    return 1;
}

// Keys that only sometimes do something. Sublime does not ask the plugin about those unless a file has the keys.
static int sometimes(term *t, uint32_t key, uint32_t mods) {
    int shift = mods == M_SHIFT;
    if (key == K_F1 + 7 && (!mods || shift) && !term_mode(t, GHOSTTY_MODE_ALT_SCREEN_SAVE) && problems_any(active_win))
        return problems_message(shift ? "B -" : "B +");
    char step[] = "G D stepIn", out[] = "G D stepOut", again[] = "G D restart";
    char *run = key == K_F1 + 10 && !mods ? step : key == K_F1 + 10 && shift ? out : key == K_F1 + 4 && mods == (M_CTRL | M_SHIFT) ? again : NULL;
    return run && run_is_on(active_win) && run_message(run);
}

int view_key(term *t, event *e) {
    key_event k = event_key(e);
    uint32_t mods = k.mods & (M_CTRL | M_SHIFT | M_ALT | M_SUPER);
    if (event_type(e) == EV_KEY && k.pressed) {
        int both = mods == (M_CTRL | M_SHIFT);
        if ((both && k.key == 'v') || (mods == M_SHIFT && k.key == K_INSERT)) { term_paste_clipboard(t); return 1; }
        if ((both && k.key == 'c') || (mods == M_CTRL && k.key == K_INSERT)) { term_copy(t); return 1; }
        if (sometimes(t, k.key, mods)) return 1;
        // Left to Sublime, for its key bindings.
        if (mods & M_SUPER || (mods & (M_CTRL | M_SHIFT)) == (M_CTRL | M_SHIFT) || (mods && k.key == '`' && mods != M_SHIFT) ||
            (mods & M_CTRL && k.key == K_TAB) || (mods & (M_CTRL | M_ALT) && k.key >= K_F1 && k.key < K_F1 + 15) ||
            k.key == K_F1 + 10 || k.key >= K_MODIFIERS) return -1;
    }
    int res = term_key(t, e);
    return event_type(e) == EV_KEY && !k.pressed ? -1 : res;
}
