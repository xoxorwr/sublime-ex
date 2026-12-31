#include "code.h"
#include "json.h"
#include "os.h"
#include "search.h"
#include "term.h"
#include "ui.h"
#include <math.h>

enum { LIST, CALL, PANELS };       // about the chosen completion; about the parameters
enum { ROWS = 9, PAD = 10, GAP = 2 }; // rows: more are scrolled to
enum { BOLD = 1, ITALIC = 2, MARKED = 4 };

typedef struct { const char *text; uint32_t color; int style; } piece;
typedef struct { piece *pieces; int n; } line;
typedef struct {
    arena mem;
    line *lines; int n;     // none: there is nothing to show
    const char *foot, *note; // foot: a link
    double x, y, h;          // CALL: where the text is that it is about, in the window
    rect r; int shown;       // where it is on screen
    int first;               // row at the top
    double wheel;
    int hot;                 // mouse on the foot
} panel;

static panel panels[PANELS];
static void *at_win;        // the window they are in
static int asked = -1;      // number of the completion that the plugin was asked about

static void refresh(rect r) { repaint_area(at_win, (rect){ r.l - 2, r.t - 2, r.r + 2, r.b + 2 }); } // with the edge

static void hide(panel *p) {
    if (p->shown) refresh(p->r);
    p->shown = p->n = 0;
}

static double row_height(void) { return look.cell_h > 0 ? look.cell_h : 18; }

static void measure(panel *p, double *w, double *h, double most) {
    *w = 0;
    for (int i = 0; i < p->n; i++) {
        double x = 0;
        for (int k = 0; k < p->lines[i].n; k++) x += ui_width(font_load(look.face, look.size, p->lines[i].pieces[k].style & (BOLD | ITALIC)), p->lines[i].pieces[k].text);
        *w = fmax(*w, x);
    }
    void *plain = font_load(look.face, look.size, 0);
    if (*p->foot || *p->note) *w = fmax(*w, ui_width(plain, p->foot) + ui_width(plain, p->note) + 3 * PAD);
    *w = fmin(*w + 2 * PAD + (p->n > ROWS ? 6 : 0), most);
    *h = (p->n < ROWS ? p->n : ROWS) * row_height() + 8 + (*p->foot || *p->note ? row_height() + 7 : 0);
}

static void draw(panel *p, void *ctx) {
    uint32_t bg = mix(look.bg, look.fg, .07), edge = mix(look.bg, look.fg, .22), dim = mix(look.bg, look.fg, .62);
    rect r = p->r;
    double row = row_height();
    fill(ctx, (rect){ r.l - 1, r.t - 1, r.r + 1, r.b + 1 }, edge);
    fill(ctx, r, bg);
    int rows = p->n < ROWS ? p->n : ROWS;
    p->first = p->first > p->n - rows ? p->n - rows : p->first < 0 ? 0 : p->first;
    double y = r.t + 4, end = r.r - PAD - (p->n > rows ? 6 : 0);
    for (int i = p->first; i < p->first + rows; i++, y += row) {
        double x = r.l + PAD;
        for (int k = 0; k < p->lines[i].n; k++) {
            piece *t = &p->lines[i].pieces[k];
            void *font = font_load(look.face, look.size, t->style & (BOLD | ITALIC));
            double w = ui_width(font, t->text);
            int over = x + w > end + 1;
            const char *s = over ? ui_shorten(font, t->text, end - x) : t->text;
            if (t->style & MARKED) fill(ctx, (rect){ x, y, fmin(x + w, end), y + row }, with_alpha(scheme_match ? scheme_match : look.fg, .3));
            text(ctx, font, s, x, y, readable(t->color, bg, 2));
            if (over) break;
            x += w;
        }
    }
    if (p->n > rows) {
        double all = rows * row, part = all * rows / p->n;
        double t = r.t + 4 + (all - part) * p->first / (p->n - rows);
        fill(ctx, (rect){ r.r - 6, t, r.r - 2, t + part }, theme_thumb ? theme_thumb : edge);
    }
    if (*p->foot || *p->note) {
        void *plain = font_load(look.face, look.size, 0);
        fill(ctx, (rect){ r.l, y + 4, r.r, y + 5 }, edge);
        y += 7;
        double w = ui_width(plain, p->foot);
        uint32_t c = readable(look.ansi[4], bg, 3);
        text(ctx, plain, p->foot, r.l + PAD, y, c);
        if (p->hot) fill(ctx, (rect){ r.l + PAD, y + row - 2, r.l + PAD + w, y + row - 1 }, c);
        double room = r.r - r.l - 3 * PAD - w;
        const char *note = ui_shorten(plain, p->note, room);
        text(ctx, plain, note, r.r - PAD - ui_width(plain, note), y, dim);
    }
}

static void put(panel *p, void *ctx, rect r) {
    if (p->shown && memcmp(&p->r, &r, sizeof r)) refresh(p->r);
    p->r = r;
    if (!p->shown) refresh(r); // all of it, whatever is being drawn now
    p->shown = 1;
    draw(p, ctx);
}

// The number in "stmod_complete {"id": 12}", -1 if the chosen one is not ours.
static int chosen(void *list) {
    static const char name[] = "stmod_complete ";
    size_t n;
    const char *s = host_completion(list, &n);
    if (!s || n < sizeof name || memcmp(s, name, sizeof name - 1)) return -1;
    int id = -1;
    for (size_t i = sizeof name; i < n && s[i] != '}'; i++) if (s[i] >= '0' && s[i] <= '9') id = (id < 0 ? 0 : id * 10) + s[i] - '0';
    return id;
}

void code_draw(void *win, void *ctx) {
    void *list = host_completions(win);
    if (list) at_win = win;
    if (win != at_win) return;
    panel *p = &panels[LIST], *call = &panels[CALL];
    int id = list ? chosen(list) : -1;
    if (id != asked) {
        asked = id;
        if (id < 0) hide(p); // until the answer comes the old one stays, or it would flicker
        else ipc_send("chosen %d", id);
    }
    rect all = host_room(win), l = list ? place(list) : (rect){ 0 };
    double w, h;
    if (list && p->n && id >= 0) {
        measure(p, &w, &h, fmin(all.r - all.l - 8, 760));
        w = fmax(w, l.r - l.l);
        double x = fmax(all.l + 4, fmin(l.l, all.r - w - 4));
        double row = row_height() + 6;
        int below = l.b + GAP + h <= all.b, above = l.t - row - h >= all.t;
        rect r = { x, l.b + GAP, x + w, l.b + GAP + h };
        if (!below && above) r.t = l.t - row - h, r.b = l.t - row; // not over the text
        put(p, ctx, r);
    } else if (!list) hide(p);
    if (call->n) {
        measure(call, &w, &h, fmin(all.r - all.l - 8, 760));
        double x = fmax(all.l + 4, fmin(call->x, all.r - w - 4));
        rect r = { x, call->y - GAP - h, x + w, call->y - GAP };
        rect other = p->shown ? p->r : l;
        int hits = r.t < all.t || (list && ((r.b > l.t && r.t < l.b) || (r.b > other.t && r.t < other.b)));
        if (hits) r.t = call->y + call->h + GAP, r.b = r.t + h; // the list is above the line then
        put(call, ctx, r);
    }
}

// The parameters in a row are dim, next to the name.
static ctl_draw_fn *orig_row;
static void row_draw(void *row, void *ctx, void *rects, int count, rect area) {
    size_t n, at = 1;
    const char *s = host_row(row, &n);
    while (s && at < n && s[at] != '(') at++;
    if (!s || at >= n) { orig_row(row, ctx, rects, count, area); return; }
    host_row_cut(row, at);
    orig_row(row, ctx, rects, count, area);
    host_row_cut(row, n);
    void *plain = host_row_font(row, -1);
    if (!plain) return;
    double x = 0;
    for (size_t i = 0, k = 0, len; i < at; i += len, k++) {
        for (len = 1; i + len < at && (s[i + len] & 0xc0) == 0x80; len++);
        x += ui_width(host_row_font(row, k), arena_copy(&scratch, s + i, len));
    }
    rect r = *bounds(row);
    text(ctx, plain, ui_shorten(plain, arena_copy(&scratch, s + at, n - at), r.r - r.l - x + 1), x, 0, with_alpha(look.fg, .5));
}
int code_install(void) { return host_hook_rows(row_draw, &orig_row); }

int code_event(void *win, event *e) {
    if (win != at_win) return -1;
    int type = event_type(e);
    if (type == EV_CLOSED) {
        at_win = NULL;
        asked = -1;
        for (int i = 0; i < PANELS; i++) panels[i].n = panels[i].shown = 0;
        return -1;
    }
    if (type != EV_BUTTON && type != EV_MOTION && type != EV_WHEEL) return -1;
    mouse_event m = event_mouse(e);
    for (int i = 0; i < PANELS; i++) {
        panel *p = &panels[i];
        if (!p->shown) continue;
        int in = inside(p->r, m.x, m.y);
        int hot = in && *p->foot && m.y > p->r.b - row_height() - 7 && m.x < p->r.l + 2 * PAD + ui_width(font_load(look.face, look.size, 0), p->foot);
        if (hot != p->hot) { p->hot = hot; refresh(p->r); }
        if (!in) continue;
        if (type == EV_WHEEL) {
            p->wheel += event_wheel(e) * 3;
            int by = p->wheel;
            p->wheel -= by;
            p->first += by;
            refresh(p->r);
        }
        if (type == EV_MOTION) host_cursor(win, CURSOR_ARROW);
        if (type == EV_BUTTON && m.pressed && m.button == B_LEFT && hot) ipc_send("code_go %d", i == LIST ? asked : -1);
        return 1;
    }
    if (type != EV_MOTION && panels[CALL].n) { hide(&panels[CALL]); ipc_send("call_over"); } // the text moves
    return -1;
}

static int show(void *arg) {
    arena mem = { 0 };
    json *j = json_read(&mem, arg);
    int id = json_number(j, "id", -1);
    panel *p = &panels[id < 0 ? CALL : LIST];
    if (!j || (id >= 0 && id != asked)) { arena_free(&mem); return 0; } // another one is chosen now
    rect old = p->r;
    int shown = p->shown;
    if (id < 0 && active_win) at_win = active_win;
    arena_free(&p->mem);
    *p = (panel){ .mem = mem, .foot = json_text(j, "foot"), .note = json_text(j, "note"), .x = json_number(j, "x", 0), .y = json_number(j, "y", 0), .h = json_number(j, "h", 0) };
    for (json *l = json_get(j, "lines") ? json_get(j, "lines")->first : NULL; l; l = l->next) {
        line *in = &arena_add(&p->mem, p->lines, p->n);
        *in = (line){ 0 };
        for (json *t = l->first; t; t = t->next) {
            json *color = t->first ? t->first->next : NULL, *style = color ? color->next : NULL;
            if (!style || !t->first->text) continue;
            arena_add(&p->mem, in->pieces, in->n) = (piece){ t->first->text, color->text ? from_hex(strtoul(color->text, NULL, 16)) : look.fg, style->number };
        }
    }
    p->shown = shown;
    p->r = old;
    if (!at_win) return 0;
    if (!p->n) hide(p);
    else repaint(at_win);
    return 0;
}

// "A json": what a panel shows: {id, lines: [[[text, color, style], ...], ...], foot, note}. For parameters without an id,
// but with the place: {x, y, h}. No lines: nothing.
int code_message(char *m) {
    if (*m != 'A' || m[1] != ' ') return 0;
    post(show, m + 2);
    return 1;
}
