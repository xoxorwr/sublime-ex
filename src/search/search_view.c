// Layout of the search panel, and what clicks do.
#include "os.h"
#include "search_view.h"
#include "undo.h"
#include <math.h>

ui_state search_ui = { .hot = -1, .mx = -1, .my = -1, .repaint = sidebar_repaint_all };

static void draw_field(void *ctx, sidebar *s, int i, rect r, double reserve, const char *hint) {
    field_draw(ctx, &s->k, &find.f[i], r, reserve, hint, find.focus == i, A_FIELD + i);
}

static void actions(void *ctx, sidebar *s, double right, double y) {
    int none = find.r.nhits ? 0 : UI_DISABLED, idle = find.f[F_QUERY].len ? 0 : UI_DISABLED;
    struct { int icon, id; const char *tip; int flags; } all[] = {
        { ICON_REFRESH, A_REFRESH, "Refresh", idle },
        { ICON_CLEAR, A_CLEAR, "Clear Search Results", idle },
        { find.tree ? ICON_LIST : ICON_TREE, A_TREE, find.tree ? "View as List" : "View as Tree", 0 },
        { find.any_open ? ICON_COLLAPSE : ICON_EXPAND, A_COLLAPSE, find.any_open ? "Collapse All" : "Expand All", none },
    };
    for (int i = 0; i < 4; i++) {
        double x = right - (4 - i) * 24;
        ui_button(ctx, &s->k, (rect){ x, y, x + 22, y + 22 }, all[i].icon, all[i].id, all[i].tip, all[i].flags);
    }
}

// A line of text that ends in a link, or continues with it below if narrow.
static void line_with_link(void *ctx, sidebar *s, double *y, double right, const char *str, const char *link, int id, const char *tip) {
    char *shown = ui_shorten(s->font, str, right - PAD);
    double x = PAD, line = shape(s->font, "Ag")->h + 4;
    text(ctx, s->font, shown, x, *y, s->c.dim);
    x += ui_width(s->font, shown);
    free(shown);
    if (link) {
        double w = ui_width(s->font, link), dash = ui_width(s->font, " - ");
        if (x + dash + w > right) { x = PAD; *y += line; }
        else { text(ctx, s->font, " - ", x, *y, s->c.dim); x += dash; }
        rect r = { x, *y, x + w, *y + line };
        text(ctx, s->font, link, x, *y, s->c.accent);
        if (ui_hot(r)) fill(ctx, (rect){ x, r.b - 3, r.r, r.b - 2 }, s->c.accent);
        ui_area(r, id, tip);
    }
    *y += line + 4;
}

void search_draw(sidebar *s, void *ctx, double width, double height) {
    static const struct { const char *label, *tip; int opt; } opts[] = {
        { "Aa", "Match Case (Alt+C)", O_CASE }, { "ab", "Match Whole Word (Alt+W)", O_WORD },
        { ".*", "Use Regular Expression (Alt+R)", O_REGEX }, { "AB", "Preserve Case (Alt+P)", O_KEEP_CASE },
    };
    double right = width - PAD, y = STRIP_H + 8;
    pthread_mutex_lock(&find.lock);
    if (find.dirty) rows_build();
    ui_begin(&search_ui);
    if (s->tab_w[0] + s->tab_w[1] + 4 * 24 + PAD < width) actions(ctx, s, right + 4, 6); // next to the tabs
    else { actions(ctx, s, right + 4, y - 4); y += 24; }

    rect chevron = { 3, y, INDENT - 3, y + (find.replacing ? 2 * BOX_H + 4 : BOX_H) };
    if (ui_hot(chevron)) fill(ctx, chevron, s->c.row);
    icon(ctx, find.replacing ? ICON_DOWN : ICON_RIGHT, 4, (chevron.t + chevron.b - ICON_SIZE) / 2, s->c.dim);
    ui_area(chevron, A_REPLACING, "Toggle Replace");

    // In a narrow side bar the options go below the inputs, to leave room for the text.
    int narrow = width < 240;
    double ox = narrow ? INDENT : right - 3 * 24, oy = narrow ? y + (find.replacing ? 2 : 1) * (BOX_H + 4) : y + 3;
    draw_field(ctx, s, F_QUERY, (rect){ INDENT, y, right, y + BOX_H }, narrow ? 0 : 3 * 24, "Search");
    if (find.replacing) draw_field(ctx, s, F_REPLACE, (rect){ INDENT, y + BOX_H + 4, right - 26, y + 2 * BOX_H + 4 }, narrow ? 0 : 24, "Replace");
    for (int i = 0; i < (find.replacing ? 4 : 3); i++) {
        rect r = { .l = ox + i * (narrow ? 22 : 24), .t = oy };
        if (i == 3 && !narrow) { r.l = right - 26 - 24; r.t += BOX_H + 4; } // inside the replace box
        r.r = r.l + 21;
        r.b = r.t + BOX_H - 6;
        ui_toggle(ctx, &s->k, r, opts[i].label, A_OPT + opts[i].opt, opts[i].tip, find.opts[opts[i].opt]);
        if (i == 1) ui_word_mark(ctx, &s->k, r, find.opts[O_WORD]);
    }
    y += BOX_H + 4;
    if (find.replacing) {
        ui_button(ctx, &s->k, (rect){ right - 22, y + 2, right, y + BOX_H - 2 }, ICON_REPLACE_ALL, A_REPLACE_ALL, "Replace All", find.r.nhits ? 0 : UI_DISABLED);
        y += BOX_H + 4;
    }
    ui_button(ctx, &s->k, (rect){ right - 22, y, right, y + 16 }, ICON_MORE, A_DETAILS, "Toggle Search Details", 0);
    if (narrow) y += find.details ? 24 : 4;
    if (find.details) {
        static const struct { const char *name, *hint; int icon, opt; const char *tip; } filters[] = {
            { "files to include", "e.g. *.ts, src/include", ICON_BOOK, O_OPEN_ONLY, "Search only in Open Files" },
            { "files to exclude", "e.g. *.md, build", ICON_GEAR, O_IGNORE, "Skip Files Listed in .gitignore" },
        };
        for (int i = 0; i < 2; i++) {
            text(ctx, s->font, filters[i].name, INDENT, y, s->c.dim);
            y += 19;
            draw_field(ctx, s, F_INCLUDE + i, (rect){ INDENT, y, right, y + BOX_H }, 24, filters[i].hint);
            ui_button(ctx, &s->k, (rect){ right - 24, y + 3, right - 3, y + BOX_H - 3 }, filters[i].icon, A_OPT + filters[i].opt,
                      filters[i].tip, find.opts[filters[i].opt] ? UI_ON : 0);
            y += BOX_H + 6;
        }
        y += 2;
    } else y += 20;
    if (*find.status) line_with_link(ctx, s, &y, right, find.status, find.r.nhits ? "Open in editor" : NULL, A_EDITOR, "Open Results in Editor");
    if (*find.undo) {
        ui_button(ctx, &s->k, (rect){ right - 18, y - 1, right, y + 17 }, ICON_CLOSE, A_UNDO_FORGET, "Keep Changes", 0);
        line_with_link(ctx, s, &y, right - 20, find.undo, "Undo", A_UNDO, "Restore the Files");
    }
    rows_draw(ctx, s, y, width, height);
    ui_tooltip(ctx, &s->k, width, height);
    pthread_mutex_unlock(&find.lock);
}

static void act(int id) {
    if (id >= A_OPT && id < A_OPT + NOPTS) { find_toggle(id - A_OPT); return; }
    switch (id) {
    case A_REFRESH: find_start(); break;
    case A_CLEAR: find_clear(); find.focus = F_QUERY; break;
    case A_TREE: find.tree ^= 1; find.dirty = 1; find.sel = -1; break;
    case A_COLLAPSE: rows_collapse_all(); break;
    case A_DETAILS: find.details ^= 1; find.focus = find.details ? F_INCLUDE : F_QUERY; break;
    case A_REPLACING: find.replacing ^= 1; find.dirty = 1; find.focus = find.replacing && find.f[F_QUERY].len ? F_REPLACE : F_QUERY; break;
    case A_REPLACE_ALL: find_replace_all(); break;
    case A_UNDO: undo_ask(); break;
    case A_UNDO_FORGET: undo_forget(); break;
    case A_EDITOR: find_in_editor(); break;
    case A_ROW_REPLACE: rows_replace(action_row); break;
    case A_ROW_DISMISS: rows_dismiss(action_row); break;
    }
}

// x, y are relative to the side bar. Keyboard focus stays in the panel, so keys
// never reach the editor by surprise; only opening a result for good gives it up.
void search_click(double x, double y, uint32_t mods) {
    static double last;
    static int last_row = -1;
    int id = ui_at(&search_ui, x, y), row = id >= A_ROW ? id - A_ROW : -1;
    int twice = row >= 0 && row == last_row && now() - last < 0.4;
    last = now();
    last_row = twice ? -1 : row;
    ui_press(&search_ui);
    if (id != find.focus) find_keep();
    if (row >= 0) {
        find.focus = F_LIST;
        rows_activate(row, twice);
    } else if (id >= 0 && id < NFIELDS) {
        field_press(&find.f[id], x, mods & M_SHIFT && find.focus == id);
        find.focus = id;
    }
    else {
        if (find.focus < 0) find.focus = F_QUERY;
        act(id);
    }
}

void search_wheel(event *e) {
    rows_scroll_to(find.scroll + event_wheel(e) * 3 * ROW_H);
}
