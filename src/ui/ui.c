#include "ui.h"
#include "os.h"
#include <math.h>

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

char *ui_shorten(void *font, const char *s, double w) {
    int len = strlen(s), lo = 0, hi = len;
    if (ui_width(font, s) <= w) return strdup(s);
    char *out = malloc(len + 4);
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
    return out;
}

static struct { rect r; int id; const char *tip; } areas[128];
static int nareas, hot = -1;
static double mx = -1, my = -1, since;

static int in(rect r, double x, double y) { return x >= r.l && x < r.r && y >= r.t && y < r.b; }

static int top(double x, double y) {
    int i = nareas - 1;
    while (i >= 0 && !in(areas[i].r, x, y)) i--;
    return i;
}

void ui_begin(void) { nareas = 0; }

void ui_area(rect r, int id, const char *tip) {
    if (nareas == 128) return;
    areas[nareas].r = r;
    areas[nareas].id = id;
    areas[nareas++].tip = tip;
}

int ui_at(double x, double y) { int i = top(x, y); return i < 0 ? -1 : areas[i].id; }
int ui_hot(rect r) { return in(r, mx, my); }

static int tip_due(void *unused) { (void)unused; sidebar_repaint_all(); return 0; }

int ui_move(double x, double y) {
    int i = top(x, y), id = i < 0 ? -1 : areas[i].id;
    mx = x;
    my = y;
    if (id == hot) return 0;
    hot = id;
    since = now();
    if (i >= 0 && areas[i].tip) after(520, tip_due);
    return 1;
}

void ui_press(void) { since = INFINITY; }

void ui_tooltip(void *ctx, sidebar *s, double width, double height) {
    int i = top(mx, my), n = 0;
    if (i < 0 || !areas[i].tip || now() - since < 0.5) return;
    char copy[200], lines[4][200] = { "" }, *save;
    double room = width - 20, w = 0, h = shape(s->font, "Ag")->h + 2;
    snprintf(copy, sizeof copy, "%s", areas[i].tip);
    for (char *word = strtok_r(copy, " ", &save); word; word = strtok_r(NULL, " ", &save)) {
        char joined[200];
        snprintf(joined, sizeof joined, "%.90s%s%.90s", lines[n], *lines[n] ? " " : "", word);
        if (*lines[n] && ui_width(s->font, joined) > room && n < 3) snprintf(lines[++n], sizeof *lines, "%s", word);
        else strcpy(lines[n], joined);
    }
    for (int j = 0; j <= n; j++) w = fmax(w, ui_width(s->font, lines[j]));
    rect a = areas[i].r, r = { .l = floor((a.l + a.r - w) / 2) - 8, .t = a.b + 4 };
    if (r.l + w + 16 > width - 4) r.l = floor(width - 20 - w);
    if (r.l < 2) r.l = 2;
    r.r = r.l + ceil(w) + 16;
    r.b = r.t + h * (n + 1) + 8;
    if (r.b > height) { r.b = a.t - 4; r.t = r.b - h * (n + 1) - 8; }
    fill(ctx, r, s->c.border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, s->c.field);
    for (int j = 0; j <= n; j++) text(ctx, s->font, lines[j], r.l + 8, r.t + 5 + j * h, s->c.fg);
}

void ui_button(void *ctx, sidebar *s, rect r, int icon_id, int id, const char *tip, int flags) {
    int over = ui_hot(r) && !(flags & UI_DISABLED);
    if (flags & UI_ON) fill(ctx, r, s->c.on);
    else if (over) fill(ctx, r, s->c.row);
    uint32_t c = flags & UI_DISABLED ? s->c.border : over || flags & UI_ON ? s->c.fg : s->c.dim;
    icon(ctx, icon_id, (r.l + r.r - ICON_SIZE) / 2, (r.t + r.b - ICON_SIZE) / 2, c);
    ui_area(r, flags & UI_DISABLED ? -1 : id, tip);
}

void ui_toggle(void *ctx, sidebar *s, rect r, const char *label, int id, const char *tip, int on) {
    if (on) {
        fill(ctx, r, s->c.accent);
        fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, s->c.on);
    } else if (ui_hot(r)) fill(ctx, r, s->c.row);
    ui_center(ctx, s->font, label, r, on || ui_hot(r) ? s->c.fg : s->c.dim);
    ui_area(r, id, tip);
}
