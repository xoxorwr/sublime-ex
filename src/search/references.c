#include "references.h"
#include "field.h"
#include "json.h"
#include "keys.h"
#include "os.h"
#include "rows.h"
#include "run.h"
#include "str.h"
#include "tree.h"

enum { NOTHING, REFERENCES, RENAMING };
enum { ON_NAME = 1, ON_LIST }; // focus
enum { A_NAME, A_CLOSE, A_RENAME };
typedef struct references {
    tree t; // first: see becomes
    struct references *next;
    void *win;
    int what, focus;
    char name[256], note[256];
    field to;
    ui_state ui;
} references;
static references *all; // one for each window that has asked; main thread only

static references *find_in(void *win) {
    references *r = all;
    while (r && r->win != win) r = r->next;
    return r;
}

static int renames(const references *r) { return r->what == RENAMING && r->to.len && strcmp(r->to.s, r->name); }
static char *becomes(tree *t, const hit *h) {
    const references *r = (references *)t;
    (void)h;
    return renames(r) ? arena_copy(&scratch, r->to.s, r->to.len) : NULL;
}

static references *made_for(void *win) {
    static arena mem;
    references *r = find_in(win);
    if (r) return r;
    if (!(r = find_in(NULL))) {
        r = arena_get(&mem, sizeof *r);
        r->next = all;
        all = r;
    }
    *r = (references){ .next = r->next, .win = win, .t = { .lock = PTHREAD_MUTEX_INITIALIZER, .sel = -1, .becomes = becomes },
                       .ui = { .hot = -1, .mx = -1, .my = -1, .repaint = sidebar_repaint_all } };
    return r;
}

static void empty(references *r) {
    results_free(&r->t.r);
    rows_forget_folders(&r->t);
    r->t.dirty = 1;
    r->t.sel = -1;
    r->t.scroll = 0;
    r->what = NOTHING;
    r->focus = 0;
    r->note[0] = 0;
}

int references_any(void *win) { references *r = win ? find_in(win) : NULL; return r && r->what; }
ui_state *references_ui(void *win) { return &made_for(win)->ui; }

void references_closed(void *win) {
    references *r = find_in(win);
    if (!r) return;
    empty(r);
    arena_free(&r->t.mem);
    arena_free(&r->t.closed.mem);
    r->win = NULL;
}

static void leave(references *r) {
    empty(r);
    sidebar_leave_mode(r->win, MODE_REFERENCES);
}

// {window, rename, name, note, files: [[path, shown path, [[line, column, text, from, to], ...]], ...]}
static int do_show(void *path) {
    arena mem = { 0 };
    size_t len;
    char *text = file_read(&mem, path, &len);
    remove(path);
    json *j = text ? json_read(&mem, text) : NULL;
    void *win = j ? run_window(json_number(j, "window", 0)) : NULL;
    if (!win) { arena_free(&mem); return 0; }
    references *r = made_for(win);
    empty(r);
    for (json *f = json_get(j, "files") ? json_get(j, "files")->first : NULL; f; f = f->next) {
        json *shown = f->first ? f->first->next : NULL;
        if (!shown || !shown->next || !f->first->text || !shown->text) continue;
        for (json *l = shown->next->first; l; l = l->next) {
            json *at[5] = { 0 };
            int n = 0;
            for (json *v = l->first; v && n < 5; v = v->next) at[n++] = v;
            if (n < 5 || !at[2]->text) continue;
            results_line(&r->t.r, f->first->text, at[0]->number, at[2]->text);
            file *in = &r->t.r.files[r->t.r.nfiles - 1];
            if (!in->rel) in->rel = arena_copy(&r->t.r.mem, shown->text, strlen(shown->text));
            results_hit(&r->t.r, at[3]->number, at[4]->number, at[1]->number, 0, NULL);
        }
    }
    r->what = json_number(j, "rename", 0) ? RENAMING : REFERENCES;
    r->t.dismiss = r->what == RENAMING ? "Leave Out (Delete)" : "Dismiss (Delete)";
    snprintf(r->name, sizeof r->name, "%s", json_text(j, "name"));
    snprintf(r->note, sizeof r->note, "%s", json_text(j, "note"));
    arena_free(&mem);
    field_set(&r->to, r->name);
    sidebar_blur();
    sidebar_show_mode(win, MODE_REFERENCES);
    references_focus(win);
    keys_settle(win);
    sidebar_repaint_all();
    return 0;
}

static int do_note(void *msg) {
    int id, at = 0;
    void *win = sscanf(msg, "%d %n", &id, &at) == 1 ? run_window(id) : NULL;
    references *r = win ? find_in(win) : NULL;
    if (r) snprintf(r->note, sizeof r->note, "%s", (char *)msg + at);
    sidebar_repaint_all();
    return 0;
}

// "R file": see do_show. "I window text": what became of the rename.
int references_message(char *m) {
    if ((*m != 'R' && *m != 'I') || m[1] != ' ') return 0;
    post(*m == 'R' ? do_show : do_note, m + 2);
    return 1;
}

// The plugin asks the server again, now with the real name, and leaves out what we do.
static void rename_all(references *r) {
    char path[200];
    int files;
    FILE *out = renames(r) && rows_left(&r->t, &files) ? temp_file(path, sizeof path) : NULL;
    if (!out) return;
    fprintf(out, "{\"window\":%d,\"to\":%s,\"without\":[", run_in(r->win)->id, json_quote(&scratch, r->to.s));
    for (int i = 0, any = 0; i < r->t.r.nhits; i++) {
        hit *h = &r->t.r.hits[i];
        if (h->gone) fprintf(out, "%s[%s,%d,%d]", any++ ? "," : "", json_quote(&scratch, r->t.r.files[h->file].path), h->line, h->col);
    }
    fputs("]}", out);
    fclose(out);
    if (!ipc_send("rename %s", path)) remove(path);
}

void references_draw(sidebar *s, void *ctx, double width, double height) {
    references *r = made_for(s->win);
    palette *c = &s->c;
    double right = width - ROW_PAD, y = STRIP_H + 8, line = shape(s->font, "Ag")->h + 4;
    int files, n = rows_left(&r->t, &files);
    if (r->t.dirty) rows_build(&r->t);
    ui_begin(&r->ui);
    if (s->tabs_w + 48 + ROW_PAD + s->tab_w < width) rows_actions(ctx, s, &r->t, width - s->tab_w, 6); // between the tabs
    else { rows_actions(ctx, s, &r->t, right + 4, y - 4); y += 24; }

    const char *lead = r->what == RENAMING ? "Rename " : "References to ";
    if (ui_width(s->font, lead) + ui_width(s->bold, r->name) > right - 26 - ROW_PAD) lead = ""; // the name matters more
    text(ctx, s->font, lead, ROW_PAD, y, c->dim);
    double x = ROW_PAD + ui_width(s->font, lead);
    text(ctx, s->bold, ui_shorten(s->bold, r->name, right - 26 - x), x, y, c->fg);
    ui_button(ctx, &s->k, (rect){ right - 20, y - 2, right + 2, y + 20 }, ICON_CLOSE, A_CLOSE, "Close", 0);
    y += line + 4;
    if (r->what == RENAMING) {
        field_draw(ctx, &s->k, &r->to, (rect){ ROW_PAD, y, right, y + BOX_H }, 0, "New name", r->focus == ON_NAME, A_NAME);
        y += BOX_H + 6;
    }
    text(ctx, s->font, n ? arena_text(&scratch, "%d in %d file%s", n, files, files == 1 ? "" : "s") : "None left", ROW_PAD, y, c->dim);
    y += line;
    list l = { ctx, s, y, 0, height, width };
    const char *note = r->note;
    for (char *part; (part = row_wrap(&l, &note, right - ROW_PAD)); y += line) text(ctx, s->font, part, ROW_PAD, y, c->fg);
    if (r->what == RENAMING) {
        char *label = arena_text(&scratch, "Rename %d", n);
        rect b = { ROW_PAD, y + 4, ROW_PAD + ui_width(s->font, label) + 24, y + 4 + 24 };
        int can = renames(r) && n;
        fill(ctx, b, c->border);
        fill(ctx, (rect){ b.l + 1, b.t + 1, b.r - 1, b.b - 1 }, can && ui_hot(b) ? c->badge : c->row);
        ui_center(ctx, s->font, label, b, can ? c->fg : c->dim);
        ui_area(b, can ? A_RENAME : -1, can ? "Rename (Enter)" : NULL);
        y = b.b;
    }
    rows_draw(ctx, s, &r->t, y + 6, width, height);
    ui_tooltip(ctx, &s->k, width, height);
}

void references_click(void *win, double x, double y, mouse_event m) {
    references *r = made_for(win);
    int files, id = ui_at(&r->ui, x, y);
    ui_press(&r->ui);
    if (m.button != B_LEFT) return;
    if (id == A_NAME) {
        field_press(&r->to, x, m.mods & M_SHIFT && r->focus == ON_NAME);
        r->focus = ON_NAME;
        return;
    }
    r->focus = ON_LIST;
    if (rows_click(&r->t, id)) r->focus = 0;
    if (id == A_CLOSE) leave(r);
    else if (id == A_RENAME) rename_all(r);
    else if (id == A_ROW_DISMISS) {
        rows_dismiss(&r->t, r->t.action);
        if (r->what == REFERENCES && !rows_left(&r->t, &files)) leave(r);
    }
    else rows_act(&r->t, id);
}

void references_wheel(void *win, event *e) {
    tree *t = &made_for(win)->t;
    rows_scroll_to(t, t->scroll + event_wheel(e) * 3 * ROW_H);
}

static void typed(field *f) {
    for (references *r = all; r; r = r->next) if (&r->to == f) r->t.dirty = 1;
    sidebar_repaint_all();
}

static int list_key(references *r, uint32_t key) {
    switch (key) {
    case K_UP: if (r->t.sel > 0 || r->what != RENAMING) break; // fall through
    case K_TAB: case 9: references_focus(r->win); return 1;
    case K_ENTER: if (rows_activate(&r->t, r->t.sel, 1)) r->focus = 0; return 1;
    case K_DELETE: rows_dismiss(&r->t, r->t.sel); return 1; // stays when empty: the next one would go to the editor
    case K_ESCAPE: r->focus = 0; return 1;
    }
    return rows_key(&r->t, key) || !(key & 0x80000000) ? 1 : -1;
}

int references_key(void *win, event *e) {
    references *r = find_in(win);
    if (!r || !r->focus) return -1;
    key_event k = event_key(e);
    if (r->focus == ON_LIST) {
        if (event_type(e) == EV_TEXT) return 1; // must not reach the editor
        return k.pressed && !(k.mods & (M_CTRL | M_ALT)) ? list_key(r, k.key) : -1;
    }
    if (event_type(e) == EV_KEY && k.pressed && !(k.mods & (M_CTRL | M_ALT))) switch (k.key) {
    case K_ENTER: rename_all(r); return 1;
    case K_ESCAPE: r->focus = 0; return 1;
    case K_DOWN: case K_TAB: case 9:
        r->focus = ON_LIST;
        if (r->t.sel < 0) rows_key(&r->t, K_DOWN);
        return 1;
    }
    return field_key(&r->to, e, typed);
}

void references_focus(void *win) {
    references *r = made_for(win);
    r->focus = r->what == RENAMING ? ON_NAME : ON_LIST;
    if (r->focus == ON_NAME) field_select_all(&r->to);
}
int references_has_focus(void) {
    for (references *r = all; r; r = r->next) if (r->focus) return 1;
    return 0;
}
int references_is_typing(void) {
    for (references *r = all; r; r = r->next) if (r->focus == ON_NAME) return 1;
    return 0;
}
int references_blur(void) {
    int had = references_has_focus();
    for (references *r = all; r; r = r->next) r->focus = 0;
    return had;
}
