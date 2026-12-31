#include "rows.h"
#include <math.h>
#include <string.h>

list rows_begin(sidebar *s, void *ctx, scroller *at, double top, double width, double height) {
    at->shown = height - top;
    at->scroll = fmax(0, fmin(at->scroll, at->content - at->shown));
    return (list){ ctx, s, top - at->scroll, top, height, width };
}
void rows_end(list *l, scroller *at) {
    double before = at->content;
    at->content = l->y + at->scroll - l->top + 6;
    if (at->scroll > fmax(0, at->content - at->shown) && before != at->content) sidebar_repaint_all(); // it got shorter
    if (at->content <= at->shown) return;
    double len = fmax(at->shown * at->shown / at->content, 16), y = l->top + (at->shown - len) * at->scroll / (at->content - at->shown);
    fill(l->ctx, (rect){ l->width - 5, y, l->width - 2, y + len }, l->s->c.thumb);
}
void rows_wheel(scroller *at, event *e) {
    at->scroll = fmax(0, fmin(at->scroll + event_wheel(e) * 3 * ROW_H, at->content - at->shown));
}

row row_next(list *l, int id, int selected, const char *tip) {
    row w = { .r = { 0, l->y, l->width - 6, l->y + ROW_H }, .right = l->width - 12 };
    l->y += ROW_H;
    w.seen = w.r.t >= l->top && w.r.b <= l->end;
    if (!w.seen) return w;
    w.hot = ui_hot(w.r);
    w.ty = floor(w.r.t + (ROW_H - shape(l->s->font, "Ag")->h) / 2);
    if (selected) fill(l->ctx, w.r, l->s->c.row);
    else if (w.hot && id >= 0) fill(l->ctx, w.r, l->s->c.hover);
    ui_area(w.r, id, tip);
    return w;
}
void row_guides(list *l, const row *w, double x) {
    for (double g = BASE; w->seen && g < x; g += STEP) fill(l->ctx, (rect){ g + 7, w->r.t, g + 8, w->r.b }, l->s->c.guide);
}
void row_icon(list *l, const row *w, int id, double x, uint32_t c) {
    if (w->seen) icon(l->ctx, id, x, w->r.t + (ROW_H - ICON_SIZE) / 2, c);
}
double row_text(list *l, const row *w, const char *s, double x, uint32_t c) {
    if (!w->seen || x >= w->right) return x;
    char *fit = ui_shorten(l->s->font, s, w->right - x);
    text(l->ctx, l->s->font, fit, x, w->ty, c);
    return x + ui_width(l->s->font, fit);
}
void row_end(list *l, row *w, const char *s, uint32_t c) {
    if (!w->seen) return;
    double x = floor(w->right - ui_width(l->s->font, s));
    text(l->ctx, l->s->font, s, x, w->ty, c);
    w->right = x - 8;
}
void row_button(list *l, row *w, int icon_id, int id, const char *tip) {
    if (!w->seen) return;
    ui_button(l->ctx, &l->s->k, (rect){ w->right - 20, w->r.t + 1, w->right + 2, w->r.b - 1 }, icon_id, id, tip, 0);
    w->right -= 24;
}

char *row_wrap(list *l, const char **s, double room) {
    const char *from = *s + strspn(*s, " "), *end = NULL;
    for (const char *p = from; *p;) {
        p += strspn(p, " ");
        p += strcspn(p, " ");
        if (end && ui_width(l->s->font, arena_copy(&scratch, from, p - from)) > room) break;
        end = p;
    }
    *s = end ? end : from;
    return end ? arena_copy(&scratch, from, end - from) : NULL;
}
void row_note(list *l, const char *s, uint32_t c) {
    for (char *line; (line = row_wrap(l, &s, l->width - BASE - NAME - ROW_PAD));) {
        row w = row_next(l, -1, 0, NULL);
        row_text(l, &w, line, BASE + NAME, c);
    }
}

const char *row_file(const char *path) { const char *s = strrchr(path, '/'); return s ? s + 1 : path; }
