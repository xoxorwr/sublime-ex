#include "search.h"
#include "hashes.h"
#include "keep_case.h"
#include "str.h"

static hashes closed; // folders and files, by path; kept across searches

static int is_closed(const char *key) { return hashes_have(&closed, hash_text(0, key)); }
static void set_closed(const char *key, int on) { hashes_put(&closed, hash_text(0, key), on); }
void rows_forget_folders(void) { closed.n = 0; }

static node *add(int kind, int depth, int index, int count, int open, char *label) {
    node *n = &arena_add(&find.mem, find.rows, find.nrows);
    *n = (node){ .kind = kind, .depth = depth, .index = index, .count = count, .open = open, .label = label };
    return n;
}

// What a match becomes, or NULL if we are not replacing or cannot tell. In scratch.
static char *replacement(const hit *h) {
    const char *to = find.f[F_REPLACE].s, *raw = find.r.lines[h->src].text + h->from;
    if (!find.replacing || !*to) return NULL;
    if (h->cut || (find.opts[O_REGEX] && !(to = h->with))) return NULL;
    char *out = find.opts[O_KEEP_CASE] ? keep_case(&scratch, raw, h->to - h->from, to) : arena_copy(&scratch, to, strlen(to));
    for (char *c = out; *c; c++) if ((unsigned char)*c < 0x20) *c = ' ';
    return out;
}

// The matched line. While replacing, the new text follows the match.
static void add_hit(int i, int depth) {
    hit *h = &find.r.hits[i];
    int end = h->start + h->len;
    char *to = replacement(h), *label = arena_text(&find.mem, "%.*s%s%s", end, h->text, to ? to : "", h->text + end);
    node *n = add(N_HIT, depth, i, 0, 0, label);
    n->from = h->start;
    n->to = end;
    n->added = to ? strlen(to) : 0;
}

static void add_file(int i, int depth, const char *name, const char *note) {
    file *f = &find.r.files[i];
    int open = !is_closed(f->rel);
    if (!f->left) return;
    node *n = add(N_FILE, depth, i, f->left, open, arena_copy(&find.mem, name, strlen(name)));
    n->note = note ? arena_copy(&find.mem, note, strlen(note)) : NULL;
    n->key = arena_copy(&find.mem, f->rel, strlen(f->rel)); // the results may go before the rows
    for (int h = f->first; open && h < f->first + f->count; h++) if (!find.r.hits[h].gone) add_hit(h, depth + 1);
}

// Files lo..hi share the first `skip` bytes of their path. Sublime sorts by
// path, so files of one folder are next to each other.
static void add_tree(int lo, int hi, int skip, int depth) {
    while (lo < hi) {
        const char *p = find.r.files[lo].rel + skip, *slash = strchr(p, '/');
        if (!slash) { add_file(lo++, depth, p, NULL); continue; }
        int len = slash + 1 - p, end = lo + 1, count = find.r.files[lo].left;
        while (end < hi && !strncmp(find.r.files[end].rel + skip, p, len)) count += find.r.files[end++].left;
        for (;;) { // fold chains of single folders into one row
            const char *next = strchr(p + len, '/');
            if (!next) break;
            int more = next + 1 - p, i = lo + 1;
            while (i < end && !strncmp(find.r.files[i].rel + skip, p, more)) i++;
            if (i < end) break;
            len = more;
        }
        if (!count) { lo = end; continue; }
        char *key = arena_copy(&find.mem, find.r.files[lo].rel, skip + len - 1);
        int open = !is_closed(key);
        node *n = add(N_DIR, depth, lo, count, open, arena_copy(&find.mem, p, len - 1));
        n->key = key;
        n->end = end;
        if (open) add_tree(lo, end, skip + len, depth + 1);
        lo = end;
    }
}

void rows_build(void) { // while drawing
    arena_empty(&find.mem);
    find.nrows = find.dirty = 0;
    if (find.tree) add_tree(0, find.r.nfiles, 0, 0);
    else for (int i = 0; i < find.r.nfiles; i++) {
        const char *rel = find.r.files[i].rel, *slash = strrchr(rel, '/');
        add_file(i, 0, slash ? slash + 1 : rel, slash ? arena_copy(&scratch, rel, slash - rel) : NULL);
    }
    if (find.sel >= find.nrows) find.sel = find.nrows - 1;
    find.any_open = 0;
    for (int i = 0; i < find.nrows; i++) find.any_open |= find.rows[i].open;
}

void rows_toggle(int i) {
    set_closed(find.rows[i].key, find.rows[i].open);
    find.dirty = 1;
}

// Close every file and folder; if all are closed already, open them.
void rows_collapse_all(void) {
    pthread_mutex_lock(&find.lock);
    if (!find.any_open) rows_forget_folders();
    else {
        for (int i = 0; i < find.r.nfiles; i++) set_closed(find.r.files[i].rel, 1);
        for (int i = 0; i < find.nrows; i++) if (find.rows[i].kind == N_DIR) set_closed(find.rows[i].key, 1);
    }
    find.dirty = 1;
    find.sel = -1;
    pthread_mutex_unlock(&find.lock);
}

void rows_activate(int i, int for_good) {
    if (i < 0 || i >= find.nrows) return;
    find.sel = i;
    if (find.rows[i].kind != N_HIT) { rows_toggle(i); return; }
    find_open_hit(find.rows[i].index, !for_good);
    if (for_good) search_blur();
}

// Rows point into the results, so leave them alone until they are up to date.
static node *lock_row(int i) {
    pthread_mutex_lock(&find.lock);
    return i >= 0 && i < find.nrows && !find.dirty ? &find.rows[i] : NULL;
}

void rows_dismiss(int i) {
    node *n = lock_row(i);
    if (n) {
        file *files = find.r.files;
        int from = n->kind == N_HIT ? n->index : files[n->index].first, end = from + 1;
        if (n->kind == N_FILE) end = from + files[n->index].count;
        if (n->kind == N_DIR) end = files[n->end - 1].first + files[n->end - 1].count;
        for (int h = from; h < end; h++) find_dismiss(&find.r.hits[h]);
        if (i < find.sel) find.sel--;
        find_count();
        find.dirty = 1;
    }
    pthread_mutex_unlock(&find.lock);
}

void rows_replace(int i) {
    node *n = lock_row(i);
    if (n && n->kind == N_HIT) find_replace_hit(n->index);
    else if (n) find_replace_files(n->index, n->kind == N_DIR ? n->end : n->index + 1);
    pthread_mutex_unlock(&find.lock);
}

void rows_step_out(void) {
    int i = find.sel;
    if (i < 0 || i >= find.nrows) return;
    if (find.rows[i].open) { rows_toggle(i); return; }
    while (i > 0 && find.rows[i].depth >= find.rows[find.sel].depth) i--;
    if (find.rows[i].depth < find.rows[find.sel].depth) rows_select(i - find.sel);
}

void rows_scroll_to(double y) {
    double max = find.nrows * (double)ROW_H - find.view_h;
    find.scroll = y > max ? max : y;
    if (find.scroll < 0) find.scroll = 0;
}

void rows_select(int dir) {
    int i = find.sel + dir;
    if (i < 0 || i >= find.nrows) return;
    find.sel = i;
    if (i * ROW_H < find.scroll) rows_scroll_to(i * ROW_H);
    if ((i + 1) * ROW_H > find.scroll + find.view_h) rows_scroll_to((i + 1) * ROW_H - find.view_h);
}
