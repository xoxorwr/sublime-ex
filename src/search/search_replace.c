// Replace in files. We ask the plugin, which shows a dialog unless it is a single
// match and answers with the open files (replace_confirmed). Then a thread
// rewrites the files that still match.
#include "keep_case.h"
#include "os.h"
#include "search.h"
#include "undo.h"

typedef struct { request req; results r; project proj; } job;
static job asked; // waits for confirmation; guarded by find.t.lock

// Copies files from..end, so the list can change meanwhile. Only match `only`, or all if -1.
static results pick(int from, int end, int only) {
    const results *r = &find.t.r;
    results o = { 0 };
    int hits = 0;
    for (int i = from; i < end; i++) hits += r->files[i].count;
    o.files = arena_get(&o.mem, (end - from + 1) * sizeof *o.files);
    o.hits = arena_get(&o.mem, (hits + 1) * sizeof *o.hits);
    o.lines = arena_get(&o.mem, (hits + 1) * sizeof *o.lines);
    for (int i = from; i < end; i++) {
        const file *f = &r->files[i];
        if (!f->left) continue;
        file *g = &o.files[o.nfiles++];
        *g = (file){ arena_copy(&o.mem, f->path, strlen(f->path)), NULL, o.nhits, f->count, 0, 0 };
        for (int j = f->first, src = -1; j < f->first + f->count; j++) {
            hit h = r->hits[j];
            const char *line = r->lines[h.src].text;
            if (h.src != src) o.lines[o.nlines++] = (source_line){ arena_copy(&o.mem, line, strlen(line)), h.line };
            src = h.src;
            h.src = o.nlines - 1;
            h.file = o.nfiles - 1;
            h.text = NULL;
            h.with = h.with ? arena_copy(&o.mem, h.with, strlen(h.with)) : NULL;
            h.gone |= h.cut || (only >= 0 && j != only);
            g->left += !h.gone;
            o.hits[o.nhits++] = h;
        }
    }
    return o;
}

static void ask(int from, int end, int only) { // lock held
    int n = 0;
    if (find.done != find.gen) { snprintf(find.status, sizeof find.status, "Still searching, try again"); return; }
    results_free(&asked.r);
    asked.req = request_now();
    asked.r = pick(from, end, only);
    for (int i = 0; i < asked.r.nfiles; i++) n += asked.r.files[i].left;
    if (!n) return;
    if (only >= 0) ipc_send("apply %d", find.gen);
    else ipc_send("confirm %d Replace %d match%s in %d file%s with \"%s\"?\n\n"
                  "The files change on disk. The search panel can undo this until you quit.",
                  find.gen, n, n == 1 ? "" : "es", asked.r.nfiles, asked.r.nfiles == 1 ? "" : "s", asked.req.f[F_REPLACE]);
}

void find_replace_all(void) {
    pthread_mutex_lock(&find.t.lock);
    if (find.stopped) snprintf(find.status, sizeof find.status, "Too many results to replace");
    else ask(0, find.t.r.nfiles, -1);
    pthread_mutex_unlock(&find.t.lock);
}

void find_replace_row(int i) {
    node *n = rows_lock(&find.t, i);
    if (n && n->kind == N_HIT) { int f = find.t.r.hits[n->index].file; ask(f, f + 1, n->index); }
    else if (n) ask(n->index, n->kind == N_DIR ? n->end : n->index + 1, -1);
    pthread_mutex_unlock(&find.t.lock);
}

// New contents for a file, or NULL if a line changed since the search.
char *replace_apply(arena *a, const char *data, size_t len, const results *r, const file *f, char **with, size_t *out_len) {
    size_t size = len + 1, pos = 0, start = len >= 3 && !memcmp(data, "\xef\xbb\xbf", 3) ? 3 : 0, o = 0;
    for (int i = 0; i < f->count; i++) if (with[i]) size += strlen(with[i]); // NULL: leave it
    char *out = arena_get(a, size);
    int at = 1;
    for (int i = 0; i < f->count; i++) {
        const hit *h = &r->hits[f->first + i];
        if (!with[i]) continue;
        const char *want = r->lines[h->src].text;
        size_t n = strlen(want);
        for (const char *nl; at < h->line; at++) {
            if (!(nl = memchr(data + start, '\n', len - start))) return NULL;
            start = nl + 1 - data;
        }
        if (n > len - start || memcmp(data + start, want, n)) return NULL;
        size_t end = start + n + (start + n < len && data[start + n] == '\r');
        if (end < len && data[end] != '\n') return NULL;
        size_t from = start + h->from;
        if (at != h->line || from < pos) return NULL;
        memcpy(out + o, data + pos, from - pos);
        o += from - pos;
        strcpy(out + o, with[i]);
        o += strlen(with[i]);
        pos = start + h->to;
    }
    memcpy(out + o, data + pos, len - pos);
    *out_len = o + len - pos;
    return out;
}

static int replace_file(arena *a, const job *j, const file *f, batch *undo) {
    if (project_modified(&j->proj, f->path)) return 0;
    char **with = arena_get(a, f->count * sizeof *with), *data, *out = NULL;
    const char *plain = j->req.f[F_REPLACE];
    size_t len, out_len;
    for (int i = 0; i < f->count; i++) {
        const hit *h = &j->r.hits[f->first + i];
        const char *to = j->req.opts[O_REGEX] ? h->with : plain;
        if (h->gone || h->cut || !to) continue; // left alone
        with[i] = j->req.opts[O_KEEP_CASE] ? keep_case(a, j->r.lines[h->src].text + h->from, h->to - h->from, to) : arena_copy(a, to, strlen(to));
    }
    if ((data = file_read(a, f->path, &len))) out = replace_apply(a, data, len, &j->r, f, with, &out_len);
    int ok = out && file_write(f->path, out, out_len);
    if (ok) undo_save(undo, f->path, data, len, out, out_len);
    else if (out) file_write(f->path, data, len); // do not leave half a file
    return ok;
}

static void *worker(void *arg) {
    job *j = arg;
    arena tmp = { 0 }; // for one file
    char msg[4000] = "";
    int n = 0, done = 0, skipped = 0, matches = 0;
    batch *undo = undo_begin();
    for (int i = 0; i < j->r.nfiles; i++) {
        arena_empty(&tmp);
        if (replace_file(&tmp, j, &j->r.files[i], undo)) { done++; matches += j->r.files[i].left; continue; }
        if (skipped++ < 20 && n < (int)sizeof msg) n += snprintf(msg + n, sizeof msg - n, "\n%s", j->r.files[i].path);
    }
    undo_commit(undo, matches);
    if (skipped) ipc_send("error Replaced in %d files. Skipped %d, because they changed, have unsaved "
                          "edits or cannot be written:\n%s", done, skipped, msg);
    arena_free(&tmp);
    arena_free(&j->r.mem);
    arena_free(&j->proj.mem); // and j
    search_restart();
    return NULL;
}

void replace_confirmed(int gen, project proj) {
    job *j = NULL;
    pthread_mutex_lock(&find.t.lock);
    if (gen == find.gen && gen == find.done && gen == asked.req.gen && asked.r.nhits) {
        j = arena_get(&proj.mem, sizeof *j);
        *j = (job){ asked.req, asked.r, proj };
        asked.r = (results){ 0 };
        find.done = 0; // no more replacing until the search ran again
        snprintf(find.status, sizeof find.status, "Replacing…");
    } else snprintf(find.status, sizeof find.status, "Search changed, nothing replaced");
    pthread_mutex_unlock(&find.t.lock);
    if (j) start_thread(worker, j);
    else arena_free(&proj.mem);
    search_repaint();
}
