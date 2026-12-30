#include "sidebar.h"
#include "widget.h"
#include <math.h>

enum { WIDTH = 440, EDGE = 6, BUTTON = 24, GAP = 4 };

void widget_place(widget *w, double left, double right) {
    double width = fmin(WIDTH, right - left - 24), h = 2 * EDGE + BOX_H + (w->replacing ? BOX_H + GAP : 0);
    w->r = (rect){ right - 12 - width, 4 + w->drop, right - 12, 4 + w->drop + h };
}

static void toggle(void *ctx, const skin *k, widget *w, double *x, double y, int option, const char *label, const char *tip) {
    rect r = { *x, y + 3, *x + 21, y + BOX_H - 3 };
    ui_toggle(ctx, k, r, label, A_OPTION + option, tip, w->options & option);
    if (option == W_WORD) ui_word_mark(ctx, k, r, w->options & option);
    *x += BUTTON;
}

static void button(void *ctx, const skin *k, double *x, double y, int picture, int id, const char *tip, int flags) {
    ui_button(ctx, k, (rect){ *x, y + 2, *x + 22, y + BOX_H - 2 }, picture, id, tip, flags);
    *x += BUTTON;
}

void widget_draw(widget *w, void *ctx, char *box, int focused) {
    char *editor = window_editor(box);
    skin k = ui_skin(w->win, editor);
    void *font = k.font;
    if (!font || w->r.r - w->r.l < 120) return;
    rect r = w->r;
    int none = w->total ? 0 : UI_DISABLED, small = r.r - r.l < 340; // small: no count
    char count[64] = "";
    if (w->total && w->at) snprintf(count, sizeof count, "%d of %d", w->at, w->total);
    else if (w->total) snprintf(count, sizeof count, "? of %d", w->total);
    else snprintf(count, sizeof count, "No results");
    double count_w = small ? 0 : fmax(ui_width(font, count), ui_width(font, "No results")) + 18;
    double y = r.t + EDGE, left = r.l + 24, right = r.r - 4 * BUTTON - EDGE - count_w, x;
    ui_begin(&w->ui);
    ui_area(r, A_NONE, NULL);
    fill(ctx, (rect){ r.l + 2, r.t + 2, r.r + 2, r.b + 2 }, 0x40000000);
    fill(ctx, r, k.c.border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, k.c.bg);

    rect arrow = { r.l + 3, y, r.l + 21, r.b - EDGE };
    if (ui_hot(arrow)) fill(ctx, arrow, k.c.row);
    icon(ctx, w->replacing ? ICON_DOWN : ICON_RIGHT, arrow.l + 1, (arrow.t + arrow.b - ICON_SIZE) / 2, k.c.dim);
    ui_area(arrow, A_EXPAND, "Toggle Replace");

    field_draw(ctx, &k, &w->f[W_QUERY], (rect){ left, y, right, y + BOX_H }, 3 * BUTTON, "Find", focused && w->focus == W_QUERY, A_FIELDS);
    x = right - 3 * BUTTON;
    toggle(ctx, &k, w, &x, y, W_CASE, "Aa", "Match Case (Alt+C)");
    toggle(ctx, &k, w, &x, y, W_WORD, "ab", "Match Whole Word (Alt+W)");
    toggle(ctx, &k, w, &x, y, W_REGEX, ".*", "Use Regular Expression (Alt+R)");
    if (!small) {
        char *shown = ui_shorten(font, count, count_w - 10);
        text(ctx, font, shown, right + 8, floor(y + (BOX_H - shape(font, "Ag")->h) / 2), w->total || !w->f[W_QUERY].len ? k.c.dim : k.c.git_conflict);
        free(shown);
    }
    x = r.r - 4 * BUTTON - EDGE + 2;
    button(ctx, &k, &x, y, ICON_ARROW_UP, A_PREVIOUS, "Previous Match (Shift+Enter)", none);
    button(ctx, &k, &x, y, ICON_ARROW_DOWN, A_NEXT, "Next Match (Enter)", none);
    button(ctx, &k, &x, y, ICON_SELECTION, A_OPTION + W_WITHIN, "Find in Selection (Alt+L)", w->options & W_WITHIN ? UI_ON : 0);
    button(ctx, &k, &x, y, ICON_CLOSE, A_CLOSE, "Close (Escape)", 0);

    if (w->replacing) {
        y += BOX_H + GAP;
        field_draw(ctx, &k, &w->f[W_REPLACE], (rect){ left, y, right, y + BOX_H }, BUTTON, "Replace", focused && w->focus == W_REPLACE, A_FIELDS + W_REPLACE);
        x = right - BUTTON;
        toggle(ctx, &k, w, &x, y, W_KEEP_CASE, "AB", "Preserve Case (Alt+P)");
        x = right + 6;
        button(ctx, &k, &x, y, ICON_REPLACE, A_REPLACE_ONE, "Replace (Enter)", none);
        button(ctx, &k, &x, y, ICON_REPLACE_ALL, A_REPLACE_EACH, "Replace All (Ctrl+Alt+Enter)", none);
    }
    ui_tooltip(ctx, &k, bounds(box)->r - bounds(box)->l, bounds(box)->b - bounds(box)->t);
}
