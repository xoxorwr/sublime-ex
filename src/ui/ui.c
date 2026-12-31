#include "ui.h"
#include "os.h"
#include <math.h>

static void *label_font_of(char *c, int depth) {
    if (is_label(c)) return label_font(c);
    void *f = NULL;
    int i = 0;
    if (depth) for (char *k = child(c); !f && is_control(k) && i++ < 50; k = sibling(k)) f = label_font_of(k, depth - 1);
    return f;
}

// The status bar's: the last there is, as the console, which can follow it, has no labels.
void *ui_font(char *editor) {
    void *last = NULL;
    int i = 0;
    for (char *k = child(editor); is_control(k) && i++ < 50; k = sibling(k)) {
        void *f = k == editor_panes(editor) ? NULL : label_font_of(k, 4);
        if (f) last = f;
    }
    return last;
}

double ui_width(void *font, const char *s) { return *s ? shape(font, s)->w : 0; }

double ui_span(void *font, const char *s, int n) {
    char part[1024];
    if (n > (int)sizeof part - 1) n = sizeof part - 1;
    memcpy(part, s, n);
    part[n] = 0;
    return ui_width(font, part);
}

void ui_center(void *ctx, void *font, const char *s, rect r, uint32_t c) {
    run *g = shape(font, s);
    text(ctx, font, s, floor(r.l + (r.r - r.l - g->w) / 2), floor(r.t + (r.b - r.t - g->h) / 2), c);
}

void ui_fit(void *font, const char *s, double w, char *out) {
    int len = strlen(s), lo = 0, hi = len;
    if (ui_width(font, s) <= w) { memcpy(out, s, len + 1); return; }
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2, cut = mid;
        while (cut > 0 && (s[cut] & 0xc0) == 0x80) cut--;
        memcpy(out, s, cut);
        strcpy(out + cut, "…");
        if (ui_width(font, out) <= w) lo = mid; else hi = mid - 1;
    }
    while (lo > 0 && (s[lo] & 0xc0) == 0x80) lo--;
    memcpy(out, s, lo);
    strcpy(out + lo, w > 8 ? "…" : "");
}

char *ui_shorten(void *font, const char *s, double w) {
    char *out = arena_get(&scratch, strlen(s) + 4);
    ui_fit(font, s, w, out);
    return out;
}

static ui_state *cur; // being drawn
static ui_state *tipped;

static int top(ui_state *u, double x, double y) {
    int i = u->n - 1;
    while (i >= 0 && !inside(u->areas[i].r, x, y)) i--;
    return i;
}

void ui_begin(ui_state *u) { cur = u; u->n = 0; }

void ui_area(rect r, int id, const char *tip) {
    if (cur->n == UI_AREAS) return;
    cur->areas[cur->n].r = r;
    cur->areas[cur->n].id = id;
    cur->areas[cur->n++].tip = tip;
}

int ui_at(ui_state *u, double x, double y) { int i = top(u, x, y); return i < 0 ? -1 : u->areas[i].id; }
int ui_hot(rect r) { return inside(r, cur->mx, cur->my); }

static int tip_due(void *unused) { (void)unused; tipped->repaint(); return 0; }

int ui_move(ui_state *u, double x, double y) {
    int i = top(u, x, y), id = i < 0 ? -1 : u->areas[i].id;
    u->mx = x;
    u->my = y;
    if (id == u->hot) return 0;
    u->hot = id;
    u->since = now();
    if (i >= 0 && u->areas[i].tip) { tipped = u; after(520, tip_due); }
    return 1;
}

void ui_press(ui_state *u) { u->since = INFINITY; }

void ui_tooltip(void *ctx, const skin *k, double width, double height) {
    int i = top(cur, cur->mx, cur->my), n = 0;
    if (i < 0 || !cur->areas[i].tip || now() - cur->since < 0.5) return;
    char **lines = NULL;
    double room = width - 20, w = 0, h = shape(k->font, "Ag")->h + 2;
    for (const char *s = cur->areas[i].tip; *s;) { // as many words as fit, or up to a new line
        const char *from = s += strspn(s, " \n"), *end = s;
        while (*s && *s != '\n') {
            s += strspn(s, " ");
            s += strcspn(s, " \n");
            if (end > from && ui_width(k->font, arena_copy(&scratch, from, s - from)) > room) break;
            end = s;
        }
        s = end;
        if (end > from) arena_add(&scratch, lines, n) = ui_shorten(k->font, arena_copy(&scratch, from, end - from), room);
    }
    rect a = cur->areas[i].r;
    double below = height - a.b - 4, above = a.t - 4;
    int up = h * n + 8 > below && above > below, most = fmax(1, ((up ? above : below) - 8) / h);
    if (n > most) { n = most; lines[n - 1] = ui_shorten(k->font, arena_text(&scratch, "%s …", lines[n - 1]), room); }
    for (int j = 0; j < n; j++) w = fmax(w, ui_width(k->font, lines[j]));
    rect r = { .l = floor((a.l + a.r - w) / 2) - 8, .t = a.b + 4 };
    if (r.l + w + 16 > width - 4) r.l = floor(width - 20 - w);
    if (r.l < 2) r.l = 2;
    r.r = r.l + ceil(w) + 16;
    if (up) r.t = a.t - 4 - h * n - 8;
    r.b = r.t + h * n + 8;
    fill(ctx, r, k->c.border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, k->c.field);
    for (int j = 0; j < n; j++) text(ctx, k->font, lines[j], r.l + 8, r.t + 5 + j * h, k->c.fg);
}

void ui_button(void *ctx, const skin *k, rect r, int icon_id, int id, const char *tip, int flags) {
    int over = ui_hot(r) && !(flags & UI_DISABLED);
    if (flags & UI_ON) fill(ctx, r, k->c.on);
    else if (over) fill(ctx, r, k->c.row);
    uint32_t c = flags & UI_DISABLED ? k->c.border : over || flags & UI_ON ? k->c.fg : k->c.dim;
    icon(ctx, icon_id, (r.l + r.r - ICON_SIZE) / 2, (r.t + r.b - ICON_SIZE) / 2, c);
    ui_area(r, flags & UI_DISABLED ? -1 : id, tip);
}

void ui_toggle(void *ctx, const skin *k, rect r, const char *label, int id, const char *tip, int on) {
    if (on) {
        fill(ctx, r, k->c.accent);
        fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, k->c.on);
    } else if (ui_hot(r)) fill(ctx, r, k->c.row);
    ui_center(ctx, k->font, label, r, on || ui_hot(r) ? k->c.fg : k->c.dim);
    ui_area(r, id, tip);
}

void ui_word_mark(void *ctx, const skin *k, rect r, int on) {
    uint32_t c = on || ui_hot(r) ? k->c.fg : k->c.dim;
    fill(ctx, (rect){ r.l + 3, r.b - 3, r.r - 3, r.b - 2 }, c);
    fill(ctx, (rect){ r.l + 3, r.b - 5, r.l + 4, r.b - 3 }, c);
    fill(ctx, (rect){ r.r - 4, r.b - 5, r.r - 3, r.b - 3 }, c);
}
