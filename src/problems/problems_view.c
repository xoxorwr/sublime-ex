#include "problems.h"

enum { FILE_ID = 1000, NOTE_ID = 2000 }; // areas: the number of a problem, or this and that of a file

// All of a text, over as many rows as it needs. at: 0 without an icon; id: -1 if it goes nowhere.
static void whole(list *l, int id, int selected, int at, uint32_t at_c, double x, const char *s, uint32_t c, const char *end) {
    double room = l->width - 12 - x - NAME - (*end ? ui_width(l->s->font, end) + 8 : 0);
    char *line = row_wrap(l, &s, room);
    for (int first = 1; line; first = 0, line = row_wrap(l, &s, room)) {
        row w = row_next(l, id, selected, NULL);
        row_guides(l, &w, x);
        if (first && at) row_icon(l, &w, at, x, at_c);
        if (first) row_end(l, &w, end, l->s->c.dim);
        row_text(l, &w, line, x + NAME, c);
    }
}

void problems_draw(sidebar *s, void *ctx, double width, double height) {
    board *b = problems_in(s->win);
    palette *c = &s->c;
    ui_begin(&b->ui);
    list l = rows_begin(s, ctx, &b->at, STRIP_H, width, height);
    l.y += 6;
    for (int i = 0; i < b->nnotes; i++) whole(&l, NOTE_ID, 0, ICON_WARNING, c->dim, 6, b->notes[i], c->dim, "");
    if (b->nnotes) l.y += 6;
    if (!b->n) row_note(&l, "None. Errors and warnings show here.", c->dim);
    for (int f = 0; f < b->nfiles; f++) {
        problem_file *file = &b->files[f];
        row h = row_next(&l, FILE_ID + f, 0, file->path);
        row_icon(&l, &h, file->folded ? ICON_RIGHT : ICON_DOWN, 6, c->dim);
        row_end(&l, &h, arena_text(&scratch, "%d", file->n), c->dim);
        row_text(&l, &h, row_file(file->path), 6 + NAME, c->fg);
        for (int i = 0; i < b->n && !file->folded; i++) {
            problem *p = &b->all[i];
            if (p->file != f || p->kind == P_NOTE) continue;
            int at = p->kind == P_ERROR ? ICON_ERROR : ICON_WARNING;
            uint32_t at_c = p->kind == P_ERROR ? c->git_conflict : c->git_changed;
            char *line = arena_text(&scratch, "%d", p->line);
            if (i != b->chosen) {
                row w = row_next(&l, i, 0, p->text);
                row_icon(&l, &w, at, BASE, at_c);
                row_end(&l, &w, line, c->dim);
                row_text(&l, &w, p->text, BASE + NAME, c->fg);
                continue;
            }
            // The chosen one opens: all that was said about it.
            double from = l.y;
            whole(&l, i, 1, at, at_c, BASE, p->text, c->fg, line);
            for (int k = i + 1; k < b->n && b->all[k].kind == P_NOTE; k++) {
                problem *n = &b->all[k];
                char *place = !n->line ? "" : strcmp(n->path, file->path) ? arena_text(&scratch, "%s:%d", row_file(n->path), n->line) : arena_text(&scratch, "%d", n->line);
                if (n->line) whole(&l, k, 0, ICON_GO, c->dim, BASE + STEP, n->text, c->dim, place);
                else whole(&l, -1, 0, 0, 0, BASE, n->text, c->dim, "");
            }
            double off = l.y > l.end ? l.y - l.end : 0;
            if (from - off < l.top) off = from - l.top;
            if (b->reveal && off) { b->at.scroll += off; sidebar_repaint_all(); }
            b->reveal = 0;
        }
    }
    rows_end(&l, &b->at);
    ui_tooltip(ctx, &s->k, width, height);
}

void problems_click(void *win, double x, double y, mouse_event m) {
    board *b = problems_in(win);
    int id = ui_at(&b->ui, x, y);
    ui_press(&b->ui);
    if (id < 0 || m.button != B_LEFT) return;
    if (id == NOTE_ID) ipc_send("lsp_settings");
    else if (id >= FILE_ID) b->files[id - FILE_ID].folded ^= 1;
    else problems_go(b, id);
}
