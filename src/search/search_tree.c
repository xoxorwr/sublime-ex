#include "tree.h"
#include "os.h"
#include "str.h"
#include "ui.h"

static int is_closed(const tree *t, const char *key) { return hashes_have(&t->closed, hash_text(0, key)); }
static void set_closed(tree *t, const char *key, int on) { hashes_put(&t->closed, hash_text(0, key), on); }
void rows_forget_folders(tree *t) { t->closed.n = 0; }

static node *add(tree *t, int kind, int depth, int index, int count, int open, char *label) {
    node *n = &arena_add(&t->mem, t->rows, t->nrows);
    *n = (node){ .kind = kind, .depth = depth, .index = index, .count = count, .open = open, .label = label };
    return n;
}

// The matched line. While replacing, the new text follows the match.
static void add_hit(tree *t, int i, int depth) {
    hit *h = &t->r.hits[i];
    int end = h->start + h->len;
    char *to = t->becomes ? t->becomes(t, h) : NULL, *label = arena_text(&t->mem, "%.*s%s%s", end, h->text, to ? to : "", h->text + end);
    node *n = add(t, N_HIT, depth, i, 0, 0, label);
    n->from = h->start;
    n->to = end;
    n->added = to ? strlen(to) : 0;
}

static void add_file(tree *t, int i, int depth, const char *name, const char *note) {
    file *f = &t->r.files[i];
    int open = !is_closed(t, f->rel);
    if (!f->left) return;
    node *n = add(t, N_FILE, depth, i, f->left, open, arena_copy(&t->mem, name, strlen(name)));
    n->note = note ? arena_copy(&t->mem, note, strlen(note)) : NULL;
    n->key = arena_copy(&t->mem, f->rel, strlen(f->rel)); // the results may go before the rows
    for (int h = f->first; open && h < f->first + f->count; h++) if (!t->r.hits[h].gone) add_hit(t, h, depth + 1);
}

// Files lo..hi share the first `skip` bytes of their path. Sublime sorts by
// path, so files of one folder are next to each other.
static void add_tree(tree *t, int lo, int hi, int skip, int depth) {
    while (lo < hi) {
        const char *p = t->r.files[lo].rel + skip, *slash = strchr(p, '/');
        if (!slash) { add_file(t, lo++, depth, p, NULL); continue; }
        int len = slash + 1 - p, end = lo + 1, count = t->r.files[lo].left;
        while (end < hi && !strncmp(t->r.files[end].rel + skip, p, len)) count += t->r.files[end++].left;
        for (;;) { // fold chains of single folders into one row
            const char *next = strchr(p + len, '/');
            if (!next) break;
            int more = next + 1 - p, i = lo + 1;
            while (i < end && !strncmp(t->r.files[i].rel + skip, p, more)) i++;
            if (i < end) break;
            len = more;
        }
        if (!count) { lo = end; continue; }
        char *key = arena_copy(&t->mem, t->r.files[lo].rel, skip + len - 1);
        int open = !is_closed(t, key);
        node *n = add(t, N_DIR, depth, lo, count, open, arena_copy(&t->mem, p, len - 1));
        n->key = key;
        n->end = end;
        if (open) add_tree(t, lo, end, skip + len, depth + 1);
        lo = end;
    }
}

void rows_build(tree *t) { // while drawing
    arena_empty(&t->mem);
    t->nrows = t->dirty = 0;
    if (!t->flat) add_tree(t, 0, t->r.nfiles, 0, 0);
    else for (int i = 0; i < t->r.nfiles; i++) {
        const char *rel = t->r.files[i].rel, *slash = strrchr(rel, '/');
        add_file(t, i, 0, slash ? slash + 1 : rel, slash ? arena_copy(&scratch, rel, slash - rel) : NULL);
    }
    if (t->sel >= t->nrows) t->sel = t->nrows - 1;
    t->any_open = 0;
    for (int i = 0; i < t->nrows; i++) t->any_open |= t->rows[i].open;
}

static void rows_toggle(tree *t, int i) {
    set_closed(t, t->rows[i].key, t->rows[i].open);
    t->dirty = 1;
}

// Close every file and folder; if all are closed already, open them.
void rows_collapse_all(tree *t) {
    pthread_mutex_lock(&t->lock);
    if (!t->any_open) rows_forget_folders(t);
    else {
        for (int i = 0; i < t->r.nfiles; i++) set_closed(t, t->r.files[i].rel, 1);
        for (int i = 0; i < t->nrows; i++) if (t->rows[i].kind == N_DIR) set_closed(t, t->rows[i].key, 1);
    }
    t->dirty = 1;
    t->sel = -1;
    pthread_mutex_unlock(&t->lock);
}

void rows_scroll_to(tree *t, double y) {
    double max = t->nrows * (double)ROW_H - t->view_h;
    t->scroll = y > max ? max : y;
    if (t->scroll < 0) t->scroll = 0;
}

static void rows_select(tree *t, int dir) {
    int i = t->sel + dir;
    if (i < 0 || i >= t->nrows) return;
    t->sel = i;
    if (i * ROW_H < t->scroll) rows_scroll_to(t, i * ROW_H);
    if ((i + 1) * ROW_H > t->scroll + t->view_h) rows_scroll_to(t, (i + 1) * ROW_H - t->view_h);
}

int rows_activate(tree *t, int i, int for_good) {
    if (i < 0 || i >= t->nrows) return 0;
    t->sel = i;
    if (t->rows[i].kind != N_HIT) { rows_toggle(t, i); return 0; }
    pthread_mutex_lock(&t->lock);
    int n = t->rows[i].index;
    if (n < t->r.nhits) {
        hit *h = &t->r.hits[n];
        ipc_send("open %d %d %d %s", !for_good, h->line, h->col, t->r.files[h->file].path);
    }
    pthread_mutex_unlock(&t->lock);
    return for_good;
}

int rows_click(tree *t, int id) {
    int row = id >= A_ROW ? id - A_ROW : -1, twice = row >= 0 && row == t->clicked_row && now() - t->clicked < 0.4;
    t->clicked = now();
    t->clicked_row = twice ? -1 : row;
    return row >= 0 && rows_activate(t, row, twice);
}

// Close a row, or go to the one that holds it.
static void step_out(tree *t) {
    int i = t->sel;
    if (i < 0 || i >= t->nrows) return;
    if (t->rows[i].open) { rows_toggle(t, i); return; }
    while (i > 0 && t->rows[i].depth >= t->rows[t->sel].depth) i--;
    if (t->rows[i].depth < t->rows[t->sel].depth) rows_select(t, i - t->sel);
}

int rows_key(tree *t, uint32_t key) {
    int page = t->view_h / ROW_H - 1, last = t->nrows - 1;
    switch (key) {
    case K_UP: rows_select(t, -1); return 1;
    case K_DOWN: rows_select(t, 1); return 1;
    case K_PAGE_UP: rows_select(t, t->sel > page ? -page : -t->sel); return 1;
    case K_PAGE_DOWN: rows_select(t, t->sel + page < last ? page : last - t->sel); return 1;
    case K_HOME: rows_select(t, -t->sel); return 1;
    case K_END: rows_select(t, last - t->sel); return 1;
    case K_LEFT: step_out(t); return 1;
    case K_RIGHT:
        if (t->sel < 0 || t->sel > last) return 1;
        if (t->rows[t->sel].kind != N_HIT && !t->rows[t->sel].open) rows_toggle(t, t->sel);
        else rows_select(t, 1);
        return 1;
    case ' ': case K_SPACE: rows_activate(t, t->sel, 0); return 1;
    }
    return 0;
}

// Rows point into the results, so leave them alone until they are up to date.
node *rows_lock(tree *t, int i) {
    pthread_mutex_lock(&t->lock);
    return i >= 0 && i < t->nrows && !t->dirty ? &t->rows[i] : NULL;
}

void rows_dismiss(tree *t, int i) {
    node *n = rows_lock(t, i);
    if (n) {
        file *files = t->r.files;
        int from = n->kind == N_HIT ? n->index : files[n->index].first, end = from + 1;
        if (n->kind == N_FILE) end = from + files[n->index].count;
        if (n->kind == N_DIR) end = files[n->end - 1].first + files[n->end - 1].count;
        for (int k = from; k < end; k++) {
            hit *h = &t->r.hits[k];
            if (h->gone) continue;
            if (t->dismissing) t->dismissing(t, h);
            h->gone = 1;
            files[h->file].left--;
        }
        if (i < t->sel) t->sel--;
        t->dirty = 1;
    }
    pthread_mutex_unlock(&t->lock);
}

int rows_left(tree *t, int *files) {
    int n = 0;
    *files = 0;
    for (int i = 0; i < t->r.nfiles; i++) { n += t->r.files[i].left; *files += t->r.files[i].left > 0; }
    return n;
}
