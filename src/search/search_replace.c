// Replace in files. We ask the plugin, which shows a dialog unless it is a single
// match and answers with the open files (replace_confirmed). Then a thread
// rewrites the files that still match.
#include "keep_case.h"
#include "os.h"
#include "search.h"
#include "undo.h"

typedef struct { request req; results r; project proj; } job;
static job asked; // waits for confirmation; guarded by find.lock

// Copies files from..end, so the list can change meanwhile. Only match `only`, or all if -1.
static results pick(int from, int end, int only) {
    const results *r = &find.r;
    results o = { 0 };
    int hits = 0;
    for (int i = from; i < end; i++) hits += r->files[i].count;
    o.files = calloc(end - from + 1, sizeof *o.files);
    o.hits = calloc(hits + 1, sizeof *o.hits);
    o.lines = calloc(hits + 1, sizeof *o.lines);
    for (int i = from; i < end; i++) {
        const file *f = &r->files[i];
        if (!f->left) continue;
        file *g = &o.files[o.nfiles++];
        *g = (file){ strdup(f->path), NULL, o.nhits, f->count, 0, 0 };
        for (int j = f->first, src = -1; j < f->first + f->count; j++) {
            hit h = r->hits[j];
            if (h.src != src) o.lines[o.nlines++] = (source_line){ strdup(r->lines[src = h.src].text), h.line };
            h.src = o.nlines - 1;
            h.file = o.nfiles - 1;
            h.text = NULL;
            h.with = h.with ? strdup(h.with) : NULL;
            h.gone |= h.cut || (only >= 0 && j != only);
            g->left += !h.gone;
            o.hits[o.nhits++] = h;
        }
    }
    return o;
}

static void ask(int from, int end, int only) { // lock held
    char msg[800];
    int n = 0;
    if (find.done != find.gen) { snprintf(find.status, sizeof find.status, "Still searching, try again"); return; }
    results_free(&asked.r);
    asked.req = request_now();
    asked.r = pick(from, end, only);
    for (int i = 0; i < asked.r.nfiles; i++) n += asked.r.files[i].left;
    if (!n) return;
    if (only >= 0) n = snprintf(msg, sizeof msg, "apply %d", find.gen);
    else n = snprintf(msg, sizeof msg, "confirm %d Replace %d match%s in %d file%s with \"%s\"?\n\n"
                      "The files change on disk. The search panel can undo this until you quit.",
                      find.gen, n, n == 1 ? "" : "es", asked.r.nfiles, asked.r.nfiles == 1 ? "" : "s", asked.req.f[F_REPLACE]);
    ipc_send(msg, n);
}

void find_replace_all(void) {
    pthread_mutex_lock(&find.lock);
    if (find.stopped) snprintf(find.status, sizeof find.status, "Too many results to replace");
    else ask(0, find.r.nfiles, -1);
    pthread_mutex_unlock(&find.lock);
}

void find_replace_files(int from, int end) { ask(from, end, -1); }
void find_replace_hit(int h) { int f = find.r.hits[h].file; ask(f, f + 1, h); }

// New contents for a file, or NULL if a line changed since the search.
char *replace_apply(const char *data, size_t len, const results *r, const file *f, char **with, size_t *out_len) {
    size_t size = len + 1, pos = 0, start = len >= 3 && !memcmp(data, "\xef\xbb\xbf", 3) ? 3 : 0, o = 0;
    for (int i = 0; i < f->count; i++) if (with[i]) size += strlen(with[i]); // NULL: leave it
    char *out = malloc(size);
    int at = 1;
    for (int i = 0; i < f->count; i++) {
        const hit *h = &r->hits[f->first + i];
        if (!with[i]) continue;
        const char *want = r->lines[h->src].text;
        size_t n = strlen(want);
        for (const char *nl; at < h->line; at++) {
            if (!(nl = memchr(data + start, '\n', len - start))) goto changed;
            start = nl + 1 - data;
        }
        if (n > len - start || memcmp(data + start, want, n)) goto changed;
        size_t end = start + n + (start + n < len && data[start + n] == '\r');
        if (end < len && data[end] != '\n') goto changed;
        size_t from = start + h->from;
        if (at != h->line || from < pos) goto changed;
        memcpy(out + o, data + pos, from - pos);
        o += from - pos;
        strcpy(out + o, with[i]);
        o += strlen(with[i]);
        pos = start + h->to;
    }
    memcpy(out + o, data + pos, len - pos);
    *out_len = o + len - pos;
    return out;
changed:
    free(out);
    return NULL;
}

static int replace_file(const job *j, const file *f, batch *undo) {
    if (project_modified(&j->proj, f->path)) return 0;
    char **with = calloc(f->count, sizeof *with), *data, *out = NULL;
    const char *plain = j->req.f[F_REPLACE];
    size_t len, out_len;
    for (int i = 0; i < f->count; i++) {
        const hit *h = &j->r.hits[f->first + i];
        const char *to = j->req.opts[O_REGEX] ? h->with : plain;
        if (h->gone || h->cut || !to) continue; // left alone
        with[i] = j->req.opts[O_KEEP_CASE] ? keep_case(j->r.lines[h->src].text + h->from, h->to - h->from, to) : strdup(to);
    }
    if ((data = file_read(f->path, &len))) out = replace_apply(data, len, &j->r, f, with, &out_len);
    for (int i = 0; i < f->count; i++) free(with[i]);
    int ok = out && file_write(f->path, out, out_len);
    if (ok) { undo_save(undo, f->path, data, len, out, out_len); data = NULL; }
    else if (out) file_write(f->path, data, len); // do not leave half a file
    free(with); free(data); free(out);
    return ok;
}

static void *worker(void *arg) {
    job *j = arg;
    char msg[4000] = "";
    int n = 0, done = 0, skipped = 0, matches = 0;
    batch *undo = undo_begin();
    for (int i = 0; i < j->r.nfiles; i++) {
        if (replace_file(j, &j->r.files[i], undo)) { done++; matches += j->r.files[i].left; continue; }
        if (skipped++ < 20 && n < (int)sizeof msg) n += snprintf(msg + n, sizeof msg - n, "\n%s", j->r.files[i].path);
    }
    undo_commit(undo, matches);
    if (skipped) {
        char all[4300];
        n = snprintf(all, sizeof all, "error Replaced in %d files. Skipped %d, because they changed, have unsaved "
                     "edits or cannot be written:\n%s", done, skipped, msg);
        ipc_send(all, n);
    }
    results_free(&j->r);
    project_free(&j->proj);
    free(j);
    search_restart();
    return NULL;
}

void replace_confirmed(int gen, project proj) {
    job *j = NULL;
    pthread_mutex_lock(&find.lock);
    if (gen == find.gen && gen == find.done && gen == asked.req.gen && asked.r.nhits) {
        j = malloc(sizeof *j);
        *j = (job){ asked.req, asked.r, proj };
        asked.r = (results){ 0 };
        find.done = 0; // no more replacing until the search ran again
        snprintf(find.status, sizeof find.status, "Replacing…");
    } else snprintf(find.status, sizeof find.status, "Search changed, nothing replaced");
    pthread_mutex_unlock(&find.lock);
    if (j) start_thread(worker, j);
    else project_free(&proj);
    search_repaint();
}
