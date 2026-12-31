#include <math.h>
#include "arena.h"
#include "drag.h"
#include "os.h"
#include "panes.h"
#include "search.h"
#include "sticky.h"
#include "str.h"

// The plugin tells where the blocks of a view are (plugin/lib/sticky.py). Which lines to show is
// found while drawing, so that they keep up with scrolling.
enum { MAX_VIEWS = 256, MAX_LINES = 20 };
static int max_lines = 5; // what the user set
typedef struct { double y, end; int row; } block; // y: of the line that opens it, end: of the one after it
typedef struct {
    void *sheet;
    int id;           // of the view, for the plugin
    arena mem;
    block *blocks; int n; // by y; they are inside each other or apart
    double line_h, height; // height: of the text then
    uint32_t bg;
    int room, asked;  // lines that the plugin keeps free around the caret; whether it was told that the text moved
    int rows[MAX_LINES], shown;
    double bottom;    // of the lines, from the top of what is visible
} sticky;
static sticky views[MAX_VIEWS];

static sticky *view_of(void *sheet) {
    for (int i = 0; sheet && i < MAX_VIEWS; i++) if (views[i].sheet == sheet) return &views[i];
    return NULL;
}

static char *text_in(char *box) {
    for (char *c = child(box); is_control(c); c = sibling(c)) if (is_sheet_text(child(c))) return child(c);
    return NULL;
}

// The lines to show if the text is scrolled to `top`. The last one moves out with the end of its block.
static int pick(const sticky *v, double top, int most, const block **out, double *shift) {
    int n = 0;
    *shift = 0;
    while (n < most && !*shift) {
        double at = top + n * v->line_h;
        const block *b = NULL;
        for (int i = 0, depth = 0; i < v->n && v->blocks[i].y < at - .5; i++)
            if (v->blocks[i].end > at + .5 && depth++ == n) { b = &v->blocks[i]; break; }
        if (!b) break;
        out[n++] = b;
        *shift = fmin(0, b->end - at - v->line_h);
    }
    return n;
}

static ctl_draw_fn *orig_draw;
static void text_draw(void *ctl, void *ctx, void *rects, int n, rect area) {
    orig_draw(ctl, ctx, rects, n, area);
    char *box = text_box(ctl);
    sticky *v = box ? view_of(box_sheet(box)) : NULL;
    if (!v) return;
    v->shown = 0;
    rect r = *bounds(ctl), see = *bounds(parent(ctl));
    double w = see.r - see.l, h = v->line_h, top = -r.t;
    if (r.b - r.t != v->height && !v->asked) { v->asked = 1; ipc_send("sticky_moved %d", v->id); }
    if (!v->n) return;
    const block *lines[MAX_LINES];
    double shift;
    int most = fmin(max_lines, (see.b - see.t) / h / 3), room = 0;
    for (int i = 0; i < 3; i++) room = fmax(room, pick(v, top - i * h, most, lines, &shift)); // before the caret gets there
    if (room != v->room) ipc_send("sticky_room %d %d", v->id, v->room = room);
    v->shown = pick(v, top, most, lines, &shift);
    if (!v->shown) return;
    for (int i = v->shown - 1; i >= 0; i--) {
        double y = top + i * h + (i == v->shown - 1 ? shift : 0);
        rect to = { -r.l, y, -r.l + w, y + h };
        fill(ctx, to, v->bg);
        text_draw_at(ctl, ctx, to, lines[i]->y);
        v->rows[i] = lines[i]->row;
    }
    v->bottom = v->shown * h + shift;
    fill(ctx, (rect){ -r.l, top + v->bottom, -r.l + w, top + v->bottom + 1 }, 0x50808080);
}

// The line of ours under the mouse, or -1.
static int line_at(void *win, double x, double y, sticky **at) {
    pane *p = pane_at(win, x, y);
    for (char *box = p ? pane_box(p->ctl) : NULL; is_control(box); box = sibling(box)) {
        sticky *v = view_of(box_sheet(box));
        char *ctl = v && v->shown ? text_in(box) : NULL;
        if (!ctl) continue;
        rect r = place(parent(ctl));
        r.b = r.t + v->bottom;
        if (!inside(r, x, y) || covered(parent(ctl), x, y)) continue;
        *at = v;
        return fmin(v->shown - 1, (y - r.t) / v->line_h);
    }
    return -1;
}

int sticky_event(void *win, event *e) {
    static int held, outside, was; // the mouse went down on a line; elsewhere; our cursor is showing
    int type = event_type(e);
    if (type != EV_BUTTON && type != EV_MOTION) return -1;
    mouse_event m = event_mouse(e);
    sticky *v;
    int line = outside || drag_busy() ? -1 : line_at(win, m.x, m.y, &v);
    if (type == EV_BUTTON && !m.pressed) {
        int res = held ? 1 : -1;
        held = outside = 0;
        return res;
    }
    if (type == EV_BUTTON) {
        if (line < 0) { outside = 1; return -1; }
        held = 1;
        if (m.button == B_LEFT) ipc_send("sticky_go %d %d", v->id, v->rows[line]);
        return 1;
    }
    if (held) return 1;
    if (line >= 0) { host_cursor(win, CURSOR_ARROW); was = 1; return 1; }
    if (was) { was = 0; host_cursor(win, CURSOR_OWN); }
    return -1;
}

static void forget(sticky *v) {
    arena_free(&v->mem);
    memset(v, 0, sizeof *v);
}

// The view is known by its id once we have met it. Before, by where it is on the screen.
static sticky *meet(int id, double x, double y) {
    sticky *free = NULL;
    for (int i = MAX_VIEWS - 1; i >= 0; i--) {
        if (views[i].sheet && views[i].id == id) return &views[i];
        if (!views[i].sheet) free = &views[i];
    }
    pane *p = active_win ? pane_at(active_win, x, y) : NULL;
    for (char *box = p ? pane_box(p->ctl) : NULL; is_control(box); box = sibling(box)) {
        char *ctl = text_in(box);
        if (!ctl || !inside(place(parent(ctl)), x, y)) continue;
        sticky *v = view_of(box_sheet(box));
        if (!v && !(v = free)) return NULL;
        forget(v);
        v->sheet = box_sheet(box);
        v->id = id;
        return v;
    }
    return NULL;
}

static int on_message(void *path) {
    arena mem = { 0 };
    size_t len;
    char *text = file_read(&mem, path, &len);
    remove(path);
    int id, used;
    double x, y, h;
    unsigned bg;
    if (!text || sscanf(text, "%d %lf %lf %lf %x\n%n", &id, &x, &y, &h, &bg, &used) != 5 || h < 1) { arena_free(&mem); return 0; }
    sticky *v = meet(id, x, y);
    if (!v) { ipc_send("sticky_lost %d", id); arena_free(&mem); return 0; }
    arena_free(&v->mem);
    v->mem = mem;
    v->blocks = NULL;
    v->n = v->asked = 0;
    v->line_h = h;
    v->bg = bg;
    for (char *s = text + used, *end; *s; s = end) {
        block b = { .y = strtod(s, &end) };
        if (end == s) break;
        b.end = strtod(end, &end);
        b.row = strtol(end, &end, 10);
        arena_add(&v->mem, v->blocks, v->n) = b;
    }
    if (!v->n && v->room) ipc_send("sticky_room %d %d", id, v->room = 0);
    pane *p;
    char *box = sheet_box(v->sheet, &p), *ctl = box ? text_in(box) : NULL;
    if (!ctl) return 0;
    v->height = bounds(ctl)->b - bounds(ctl)->t;
    repaint_area(p->win, place(parent(ctl)));
    return 0;
}

// "O number": the most lines to show.
// "O path": a file with the blocks of a view: id, a place in it on the screen, line height, background;
// then a line for each block: y, end, row.
int sticky_message(char *m) {
    if (*m != 'O' || m[1] != ' ') return 0;
    if (m[2] >= '0' && m[2] <= '9') max_lines = fmin(MAX_LINES, atoi(m + 2));
    else post(on_message, m + 2);
    return 1;
}

static void gone(void *sheet) {
    sticky *v = view_of(sheet);
    if (v) forget(v);
}

int sticky_install(void) { return host_hook_text_over(text_draw, &orig_draw) || host_on_sheet_gone(gone); }
