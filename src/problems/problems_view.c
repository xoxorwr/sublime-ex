#include "problems.h"

enum { FILE_ID = 1000 }; // areas: the number of a problem, or this and that of a file

void problems_draw(sidebar *s, void *ctx, double width, double height) {
    board *b = problems_in(s->win);
    palette *c = &s->c;
    ui_begin(&b->ui);
    list l = rows_begin(s, ctx, &b->at, STRIP_H, width, height);
    l.y += 6;
    if (!b->n) row_note(&l, "None. Errors and warnings of builds in the Run tab show here.", c->dim);
    for (int f = 0; f < b->nfiles; f++) {
        problem_file *file = &b->files[f];
        row h = row_next(&l, FILE_ID + f, 0, file->path);
        row_icon(&l, &h, file->folded ? ICON_RIGHT : ICON_DOWN, 6, c->dim);
        row_end(&l, &h, arena_text(&scratch, "%d", file->n), c->dim);
        row_text(&l, &h, row_file(file->path), 6 + NAME, c->fg);
        for (int i = 0; i < b->n && !file->folded; i++) {
            problem *p = &b->all[i];
            if (p->file != f) continue;
            int note = p->kind == P_NOTE, elsewhere = strcmp(p->path, file->path);
            if (b->reveal && i == b->chosen) {
                double off = l.y < l.top ? l.y - l.top : l.y + ROW_H > l.end ? l.y + ROW_H - l.end : 0;
                b->reveal = 0;
                if (off) { b->at.scroll += off + (off < 0 ? -ROW_H : ROW_H); sidebar_repaint_all(); }
            }
            row w = row_next(&l, i, i == b->chosen, arena_text(&scratch, "%s  %s:%d", p->text, row_file(p->path), p->line));
            double x = BASE + (note ? STEP : 0);
            row_guides(&l, &w, x);
            if (!note) row_icon(&l, &w, p->kind == P_ERROR ? ICON_ERROR : ICON_WARNING, x, p->kind == P_ERROR ? c->git_conflict : c->git_changed);
            row_end(&l, &w, elsewhere ? arena_text(&scratch, "%s:%d", row_file(p->path), p->line) : arena_text(&scratch, "%d", p->line), c->dim);
            row_text(&l, &w, p->text, x + (note ? 0 : NAME), note ? c->dim : c->fg);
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
    if (id >= FILE_ID) b->files[id - FILE_ID].folded ^= 1;
    else problems_go(b, id);
}
