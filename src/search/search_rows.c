// Draws the result rows, with buttons on the row under the mouse.
#include "filetype.h"
#include "search_view.h"
#include <math.h>

int action_row = -1;

static void draw_row(void *ctx, sidebar *s, int i, double y, double width) {
    node *n = &find.rows[i];
    rect r = { 0, y, width - 6, y + ROW_H };
    int over = ui_hot(r);
    double x = PAD - 4 + n->depth * 12, right = width - 10;
    double ty = floor(y + (ROW_H - shape(s->font, "Ag")->h) / 2);
    if (i == find.sel) fill(ctx, r, s->c.row);
    else if (over) fill(ctx, r, s->c.hover);
    ui_area(r, A_ROW + i, NULL);
    for (int d = 1; d <= n->depth; d++) // indent guides
        fill(ctx, (rect){ PAD + 3 + (d - 1) * 12, y, PAD + 4 + (d - 1) * 12, y + ROW_H }, s->c.guide);
    if (over) {
        rect b = { right - 20, y + 1, right, y + ROW_H - 1 };
        action_row = i;
        ui_button(ctx, &s->k, b, ICON_CLOSE, A_ROW_DISMISS, "Dismiss (Delete)", 0);
        right -= 22;
        if (find.replacing) {
            b.l -= 22;
            b.r -= 22;
            ui_button(ctx, &s->k, b, n->kind == N_HIT ? ICON_REPLACE : ICON_REPLACE_ALL, A_ROW_REPLACE, n->kind == N_HIT ? "Replace" : "Replace All", 0);
            right -= 22;
        }
    } else if (n->kind != N_HIT) {
        char num[16];
        snprintf(num, sizeof num, "%d", n->count);
        double w = fmax(ui_width(s->font, num) + 10, 18);
        rect badge = { floor(right - w), y + 3, right, y + ROW_H - 3 };
        fill(ctx, badge, s->c.badge);
        ui_center(ctx, s->font, num, badge, s->c.fg);
        right = badge.l - 6;
    }
    if (n->kind != N_HIT) icon(ctx, n->open ? ICON_DOWN : ICON_RIGHT, x, y + (ROW_H - ICON_SIZE) / 2, s->c.dim);
    x += 18;
    uint32_t name = s->c.fg;
    if (n->kind == N_FILE) {
        char git[2] = { find.r.files[n->index].git };
        icon(ctx, file_icon(n->label), x, y + (ROW_H - ICON_SIZE) / 2, s->c.dim);
        x += 20;
        if (*git) {
            name = *git == '!' ? s->c.git_conflict : *git == 'M' || *git == 'R' || *git == 'D' ? s->c.git_changed : s->c.git_new;
            right -= ui_width(s->font, git);
            text(ctx, s->font, git, right, ty, name);
            right -= 6;
        }
    }
    if (!n->fit || n->fit_w != right - x) {
        if (!n->fit) n->fit = arena_get(&find.mem, strlen(n->label) + 4);
        ui_fit(s->font, n->label, right - x, n->fit);
        n->fit_w = right - x;
    }
    if (n->kind == N_HIT) { // match, then what replaces it
        int len = strlen(n->fit), at[3] = { n->from, n->to, n->to + n->added };
        double px[3];
        for (int k = 0; k < 3; k++) {
            if (at[k] > len) at[k] = len;
            while (at[k] && (n->fit[at[k]] & 0xc0) == 0x80) k ? at[k]++ : at[k]--; // the ellipsis may cover an end
            px[k] = x + ui_span(s->font, n->fit, at[k]);
        }
        fill(ctx, (rect){ px[0], y + 2, px[1], y + ROW_H - 2 }, n->added ? s->c.removed : s->c.match);
        fill(ctx, (rect){ px[1], y + 2, px[2], y + ROW_H - 2 }, s->c.added);
        text(ctx, s->font, n->fit, x, ty, s->c.fg);
        if (n->added) fill(ctx, (rect){ px[0], y + ROW_H / 2, px[1], y + ROW_H / 2 + 1 }, s->c.fg);
        return;
    }
    text(ctx, s->font, n->fit, x, ty, name);
    if (!n->note) return;
    x += ui_width(s->font, n->fit) + 8;
    text(ctx, s->font, ui_shorten(s->font, n->note, right - x), x, ty, s->c.dim);
}

void rows_draw(void *ctx, sidebar *s, double y, double width, double height) {
    action_row = -1;
    find.view_h = (int)((height - y) / ROW_H) * ROW_H;
    if (find.view_h < 0) find.view_h = 0;
    rows_scroll_to(find.scroll);
    int first = (int)(find.scroll / ROW_H + 0.5), fit = find.view_h / ROW_H;
    find.scroll = first * ROW_H;
    for (int i = first; i < find.nrows && i < first + fit; i++) draw_row(ctx, s, i, y + (i - first) * ROW_H, width);
    if (find.nrows > fit && fit > 0) {
        double len = fmax(find.view_h * fit / find.nrows, 12), at = y + (find.view_h - len) * first / (find.nrows - fit);
        fill(ctx, (rect){ width - 5, at, width - 2, at + len }, s->c.thumb);
    }
}
