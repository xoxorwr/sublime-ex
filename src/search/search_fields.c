#include "search_view.h"
#include <math.h>

// Where each field's text was drawn, to turn mouse positions into characters.
static struct { double x; int from; } drawn[NFIELDS];
static void *drawn_font;
static int dragging = -1;

void field_draw(void *ctx, sidebar *s, int i, rect r, double reserve, const char *hint) {
    field *f = &find.f[i];
    int focused = find.focus == i, from = 0; // from: first character shown
    fill(ctx, r, focused ? s->c.accent : s->c.border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, s->c.field);
    ui_area(r, A_FIELD + i, NULL);
    double room = r.r - r.l - 12 - reserve, x = r.l + 6;
    if (dragging == i) from = drawn[i].from; // do not scroll under the mouse
    else while (from < f->caret && ui_span(s->font, f->s + from, f->caret - from) > room)
        do from++; while ((f->s[from] & 0xc0) == 0x80);
    drawn[i].x = x;
    drawn[i].from = from;
    drawn_font = s->font;
    double h = shape(s->font, "Ag")->h, ty = floor(r.t + (BOX_H - h) / 2);
    int a = sel_from(f), b = sel_to(f);
    if (focused && a != b && b > from) {
        double x0 = a > from ? ui_span(s->font, f->s + from, a - from) : 0, x1 = ui_span(s->font, f->s + from, b - from);
        if (x1 > room) x1 = room;
        if (x0 < x1) fill(ctx, (rect){ x + x0, ty, x + x1, ty + h }, s->c.select);
    }
    char *shown = ui_shorten(s->font, f->len ? f->s + from : hint, room);
    text(ctx, s->font, shown, x, ty, f->len ? s->c.fg : s->c.dim);
    free(shown);
    if (!focused || f->caret < from) return;
    x += ui_span(s->font, f->s + from, f->caret - from);
    if (x <= r.l + 7 + room) fill(ctx, (rect){ x, ty, x + 1, ty + h }, s->c.fg);
}

static int char_at(int i, double x) {
    field *f = &find.f[i];
    int at = drawn[i].from;
    double last = 0;
    if (!drawn_font) return f->len;
    if (x < drawn[i].x && at) return at - 1; // drag past the left edge
    while (at < f->len) {
        int next = at + 1;
        while ((f->s[next] & 0xc0) == 0x80) next++;
        double w = ui_span(drawn_font, f->s + drawn[i].from, next - drawn[i].from);
        if (x - drawn[i].x < (last + w) / 2) break;
        last = w;
        at = next;
    }
    return at;
}

void field_press(int i, double x, int extend) {
    field *f = &find.f[i];
    int same = find.focus == i;
    find.focus = dragging = i;
    f->caret = char_at(i, x);
    if (!same || !extend) f->anchor = f->caret;
}

int search_drag(double x) {
    if (dragging < 0) return 0;
    field *f = &find.f[dragging];
    int at = char_at(dragging, x);
    while (at > 0 && (f->s[at] & 0xc0) == 0x80) at--;
    if (at == f->caret) return 0;
    f->caret = at;
    if (at < drawn[dragging].from) drawn[dragging].from = at;
    return 1;
}

void search_release(void) { dragging = -1; }
