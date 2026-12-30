#include "history.h"
#include "os.h"
#include "search.h"
#include "undo.h"

static void changed(field *f) {
    if (f != &find.f[F_REPLACE]) { find_start(); return; }
    find.dirty = 1; // the list shows the replacements
    if (find.opts[O_REGEX]) find_again(); // fills them in
}

static void edited(field *f) { history_leave(f - find.f); changed(f); }

void field_set(field *f, const char *s) {
    snprintf(f->s, sizeof f->s, "%s", s);
    f->len = f->caret = f->anchor = strlen(f->s);
    changed(f);
}

static void erase(field *f, int from, int to) {
    memmove(f->s + from, f->s + to, f->len - to + 1);
    f->len -= to - from;
    f->caret = f->anchor = from;
}

void field_insert(field *f, const char *s, int n) {
    if (n <= 0) return;
    if (f->len - (sel_to(f) - sel_from(f)) + n >= (int)sizeof f->s) return;
    erase(f, sel_from(f), sel_to(f));
    memmove(f->s + f->caret + n, f->s + f->caret, f->len - f->caret + 1);
    memcpy(f->s + f->caret, s, n);
    f->len += n;
    f->anchor = f->caret += n;
    edited(f);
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

static void focus_next(int dir) {
    int i = find.focus;
    do i = (i + dir + NFIELDS) % NFIELDS;
    while ((i == F_REPLACE && !find.replacing) || (i >= F_INCLUDE && !find.details));
    find.focus = i;
    field_select_all(&find.f[i]);
}

static void paste(const char *text) { // first line only
    if (!text || find.focus < 0 || find.focus >= NFIELDS) return;
    field_insert(&find.f[find.focus], text, strcspn(text, "\r\n"));
    search_repaint();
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
    case ' ': rows_activate(find.sel, 0); return 1;
    case K_DELETE: rows_dismiss(find.sel); return 1;
    case K_TAB: case 9: search_focus(); return 1;
    case K_ESCAPE: find.focus = -1; return 1;
    }
    return key & 0x80000000 ? -1 : 1;
}

int search_has_focus(void) { return find.focus >= 0; }

int search_key(event *e) {
    key_event k = event_key(e);
    int typed = event_type(e) == EV_TEXT;
    if (find.focus < 0) return -1;
    if (find.focus == F_LIST) {
        if (typed) return 1; // must not reach the editor
        return k.pressed ? list_key(k.key, k.mods) : -1;
    }
    field *f = &find.f[find.focus];
    uint32_t key = k.key, mods = k.mods;
    char buf[4];
    if (typed) { field_insert(f, buf, utf8(k.text, buf)); return 1; }
    if (!k.pressed) return -1;
    int ctrl = (mods & (M_CTRL | M_ALT)) == M_CTRL, shift = mods & M_SHIFT;
    int from = sel_from(f), to = sel_to(f), at = f->caret;
    if (ctrl && !shift && key == 'a') { field_select_all(f); return 1; }
    if (ctrl && (key == 'z' || key == 'y')) return 1; // not for the editor
    if (ctrl && !shift && key == 'v') { clipboard_paste(paste); return 1; }
    if (ctrl && !shift && (key == 'c' || key == 'x')) {
        if (from == to) return 1;
        clipboard_copy(f->s + from, to - from);
        if (key == 'x') { erase(f, from, to); edited(f); }
        return 1;
    }
    if ((mods & M_ALT) && !(mods & M_CTRL)) { // same letters as VS Code
        int o = key == 'c' ? O_CASE : key == 'w' ? O_WORD : key == 'r' ? O_REGEX : key == 'p' ? O_KEEP_CASE : -1;
        if (o < 0) return -1;
        find_toggle(o);
        return 1;
    }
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
    case K_TAB: case 9: history_keep(); focus_next(shift ? -1 : 1); return 1;
    case K_ENTER: history_keep(); find_start(); return 1;
    case K_ESCAPE: find.focus = -1; return 1;
    case K_UP: history_move(find.focus, -1); return 1;
    case K_DOWN:
        if (history_move(find.focus, 1)) return 1;
        history_keep();
        if (!find.nrows) return 1;
        find.focus = F_LIST;
        if (find.sel < 0) rows_select(1);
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

void search_focus(void) {
    find.focus = F_QUERY;
    field_select_all(&find.f[F_QUERY]);
}

int search_blur(void) {
    int had = find.focus >= 0;
    find.focus = -1;
    return had;
}
