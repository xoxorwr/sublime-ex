#include "field.h"
#include "os.h"
#include <math.h>

static field *held; // the mouse is selecting in it

void field_set(field *f, const char *s) {
    snprintf(f->s, sizeof f->s, "%s", s);
    f->len = f->caret = f->anchor = strlen(f->s);
}

static void erase(field *f, int from, int to) {
    memmove(f->s + from, f->s + to, f->len - to + 1);
    f->len -= to - from;
    f->caret = f->anchor = from;
}

int field_insert(field *f, const char *s, int n) {
    if (n <= 0 || f->len - (sel_to(f) - sel_from(f)) + n >= (int)sizeof f->s) return 0;
    erase(f, sel_from(f), sel_to(f));
    memmove(f->s + f->caret + n, f->s + f->caret, f->len - f->caret + 1);
    memcpy(f->s + f->caret, s, n);
    f->len += n;
    f->anchor = f->caret += n;
    return 1;
}

void field_select_all(field *f) { f->anchor = 0; f->caret = f->len; }

static int step(field *f, int dir) { // move over one UTF-8 character
    int at = f->caret;
    do at += dir; while (at > 0 && at < f->len && (f->s[at] & 0xc0) == 0x80);
    return at < 0 ? 0 : at > f->len ? f->len : at;
}

static int step_word(field *f, int dir) {
    int at = f->caret, ahead = dir > 0 ? 0 : -1;
    while (at + dir >= 0 && at + dir <= f->len && f->s[at + ahead] == ' ') at += dir;
    while (at + dir >= 0 && at + dir <= f->len && f->s[at + ahead] != ' ') at += dir;
    return at;
}

static int utf8(uint32_t c, char *o) {
    if (c < 0x20 || c == 0x7f || c > 0x10ffff) return 0;
    if (c < 0x80) { o[0] = c; return 1; }
    int n = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    for (int i = n - 1; i; i--, c >>= 6) o[i] = 0x80 | (c & 63);
    o[0] = (0xf00 >> n) | c;
    return n;
}

static struct { field *f; void (*edited)(field *); } pasting;
static void paste(const char *text) { // first line only
    if (text && pasting.f && field_insert(pasting.f, text, strcspn(text, "\r\n"))) pasting.edited(pasting.f);
    pasting.f = NULL;
}

int field_key(field *f, event *e, void (*edited)(field *)) {
    key_event k = event_key(e);
    uint32_t key = k.key, mods = k.mods;
    char buf[4];
    if (event_type(e) == EV_TEXT) {
        if (field_insert(f, buf, utf8(k.text, buf))) edited(f);
        return 1;
    }
    if (!k.pressed) return -1;
    int ctrl = (mods & (M_CTRL | M_ALT)) == M_CTRL, shift = mods & M_SHIFT;
    int from = sel_from(f), to = sel_to(f), at = f->caret;
    if (ctrl && !shift && key == 'a') { field_select_all(f); return 1; }
    if (ctrl && (key == 'z' || key == 'y')) return 1; // not for the editor
    if (ctrl && !shift && key == 'v') {
        pasting.f = f;
        pasting.edited = edited;
        clipboard_paste(paste);
        return 1;
    }
    if (ctrl && !shift && (key == 'c' || key == 'x')) {
        if (from == to) return 1;
        clipboard_copy(f->s + from, to - from);
        if (key == 'x') { erase(f, from, to); edited(f); }
        return 1;
    }
    if ((mods & M_ALT) && !(mods & M_CTRL)) return -1;
    int moves = key == K_LEFT || key == K_RIGHT || key == K_HOME || key == K_END;
    if ((mods & M_CTRL) && !(ctrl && (moves || key == K_BACKSPACE || key == K_DELETE))) return -1;
    switch (key) {
    case K_BACKSPACE: case K_DELETE:
        if (from == to) {
            int dir = key == K_DELETE ? 1 : -1, other = ctrl ? step_word(f, dir) : step(f, dir);
            if (other == at) return 1;
            from = other < at ? other : at;
            to = other < at ? at : other;
        }
        erase(f, from, to);
        edited(f);
        return 1;
    // Without shift, an arrow first closes the selection at that end.
    case K_LEFT: at = !shift && !ctrl && from != to ? from : ctrl ? step_word(f, -1) : step(f, -1); break;
    case K_RIGHT: at = !shift && !ctrl && from != to ? to : ctrl ? step_word(f, 1) : step(f, 1); break;
    case K_HOME: at = 0; break;
    case K_END: at = f->len; break;
    default: return key & 0x80000000 ? -1 : 0;
    }
    f->caret = at;
    if (!shift) f->anchor = at;
    return 1;
}

void field_draw(void *ctx, const skin *k, field *f, rect r, double reserve, const char *hint, int focused, int id) {
    int from = 0;
    fill(ctx, r, focused ? k->c.accent : k->c.border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, k->c.field);
    ui_area(r, id, NULL);
    double room = r.r - r.l - 12 - reserve, x = r.l + 6;
    if (held == f) from = f->from; // do not scroll under the mouse
    else while (from < f->caret && ui_span(k->font, f->s + from, f->caret - from) > room)
        do from++; while ((f->s[from] & 0xc0) == 0x80);
    f->x = x;
    f->from = from;
    f->font = k->font;
    double h = shape(k->font, "Ag")->h, ty = floor(r.t + (BOX_H - h) / 2);
    int a = sel_from(f), b = sel_to(f);
    if (focused && a != b && b > from) {
        double x0 = a > from ? ui_span(k->font, f->s + from, a - from) : 0, x1 = ui_span(k->font, f->s + from, b - from);
        if (x1 > room) x1 = room;
        if (x0 < x1) fill(ctx, (rect){ x + x0, ty, x + x1, ty + h }, k->c.select);
    }
    char *shown = ui_shorten(k->font, f->len ? f->s + from : hint, room);
    text(ctx, k->font, shown, x, ty, f->len ? k->c.fg : k->c.dim);
    free(shown);
    if (!focused || f->caret < from) return;
    x += ui_span(k->font, f->s + from, f->caret - from);
    if (x <= r.l + 7 + room) fill(ctx, (rect){ x, ty, x + 1, ty + h }, k->c.fg);
}

static int char_at(field *f, double x) {
    int at = f->from;
    double last = 0;
    if (!f->font) return f->len;
    if (x < f->x && at) return at - 1; // drag past the left edge
    while (at < f->len) {
        int next = at + 1;
        while ((f->s[next] & 0xc0) == 0x80) next++;
        double w = ui_span(f->font, f->s + f->from, next - f->from);
        if (x - f->x < (last + w) / 2) break;
        last = w;
        at = next;
    }
    return at;
}

void field_press(field *f, double x, int extend) {
    held = f;
    f->caret = char_at(f, x);
    if (!extend) f->anchor = f->caret;
}

int field_drag(double x) {
    if (!held) return 0;
    int at = char_at(held, x);
    while (at > 0 && (held->s[at] & 0xc0) == 0x80) at--;
    if (at == held->caret) return 0;
    held->caret = at;
    if (at < held->from) held->from = at;
    return 1;
}

void field_release(void) { held = NULL; }
