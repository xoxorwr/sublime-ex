#include "history.h"
#include "os.h"
#include "search.h"
#include "undo.h"

static history past[NFIELDS];

static void changed(field *f) {
    if (f != &find.f[F_REPLACE]) find_start();
    else {
        find.dirty = 1; // the list shows the replacements
        if (find.opts[O_REGEX]) find_again(); // fills them in
    }
    sidebar_repaint_all();
}

static void edited(field *f) { history_leave(&past[f - find.f]); changed(f); }

void find_type(int i, const char *s) {
    if (field_insert(&find.f[i], s, strlen(s))) edited(&find.f[i]);
}

void find_keep(void) { for (int i = 0; i < NFIELDS; i++) history_keep(&past[i], find.f[i].s); }

int find_browse(int i, int dir) {
    const char *s = history_move(&past[i], find.f[i].s, dir);
    if (s) { field_set(&find.f[i], s); changed(&find.f[i]); }
    return s != NULL;
}

static void focus_next(int dir) {
    int i = find.focus;
    do i = (i + dir + NFIELDS) % NFIELDS;
    while ((i == F_REPLACE && !find.replacing) || (i >= F_INCLUDE && !find.details));
    find.focus = i;
    field_select_all(&find.f[i]);
}

static int list_key(uint32_t key, uint32_t mods) {
    int page = find.view_h / ROW_H - 1, last = find.nrows - 1;
    if ((mods & (M_CTRL | M_ALT)) == M_CTRL && key == 'z') { undo_ask(); return 1; }
    if (mods & (M_CTRL | M_ALT)) return -1;
    switch (key) {
    case K_UP: if (find.sel <= 0) search_focus(); else rows_select(-1); return 1;
    case K_DOWN: rows_select(1); return 1;
    case K_PAGE_UP: rows_select(find.sel > page ? -page : -find.sel); return 1;
    case K_PAGE_DOWN: rows_select(find.sel + page < last ? page : last - find.sel); return 1;
    case K_HOME: rows_select(-find.sel); return 1;
    case K_END: rows_select(last - find.sel); return 1;
    case K_LEFT: rows_step_out(); return 1;
    case K_RIGHT:
        if (find.sel < 0 || find.sel > last) return 1;
        if (find.rows[find.sel].kind != N_HIT && !find.rows[find.sel].open) rows_toggle(find.sel);
        else rows_select(1);
        return 1;
    case K_ENTER: rows_activate(find.sel, 1); return 1;
    case ' ': case K_SPACE: rows_activate(find.sel, 0); return 1;
    case K_DELETE: rows_dismiss(find.sel); return 1;
    case K_TAB: case 9: search_focus(); return 1;
    case K_ESCAPE: find.focus = -1; return 1;
    }
    return key & 0x80000000 ? -1 : 1;
}

int search_has_focus(void) { return find.focus >= 0; }
int search_is_browsing(void) { return find.focus == F_LIST; }

int search_key(event *e) {
    key_event k = event_key(e);
    uint32_t key = k.key;
    if (find.focus < 0) return -1;
    if (find.focus == F_LIST) {
        if (event_type(e) == EV_TEXT) return 1; // must not reach the editor
        return k.pressed ? list_key(key, k.mods) : -1;
    }
    if (event_type(e) == EV_KEY && k.pressed && (k.mods & (M_ALT | M_CTRL)) == M_ALT) { // same letters as VS Code
        int o = key == 'c' ? O_CASE : key == 'w' ? O_WORD : key == 'r' ? O_REGEX : key == 'p' ? O_KEEP_CASE : -1;
        if (o < 0) return -1;
        find_toggle(o);
        return 1;
    }
    if (event_type(e) == EV_KEY && k.pressed && !(k.mods & M_CTRL)) switch (key) {
    case K_TAB: case 9: find_keep(); focus_next(k.mods & M_SHIFT ? -1 : 1); return 1;
    case K_ENTER: find_keep(); find_start(); return 1;
    case K_ESCAPE: find.focus = -1; return 1;
    case K_UP: find_browse(find.focus, -1); return 1;
    case K_DOWN:
        if (find_browse(find.focus, 1)) return 1;
        find_keep();
        if (!find.nrows) return 1;
        find.focus = F_LIST;
        if (find.sel < 0) rows_select(1);
        return 1;
    }
    return field_key(&find.f[find.focus], e, edited);
}

void search_focus(void) {
    find.focus = F_QUERY;
    field_select_all(&find.f[F_QUERY]);
}

int search_blur(void) {
    int had = find.focus >= 0;
    find.focus = -1;
    return had;
}
