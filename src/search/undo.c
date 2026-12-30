#include "undo.h"
#include "os.h"
#include "search.h"
#include "str.h"

enum { MAX_BYTES = 256 << 20 }; // older batches go first; the latest is always kept

typedef struct { char *path, *old; size_t old_len, len; uint64_t hash; } saved; // len, hash: what we wrote
struct batch { saved *files; int n, matches; size_t bytes; batch *next; };
typedef struct { batch *b; project proj; } job;
static batch *latest, *asked; // guarded by find.lock

static void batch_free(batch *b) {
    for (int i = 0; i < b->n; i++) { free(b->files[i].path); free(b->files[i].old); }
    free(b->files);
    free(b);
}

static void notice(void) { // lock held
    batch *b = latest;
    find.undo[0] = 0;
    if (b) snprintf(find.undo, sizeof find.undo, "Replaced %d match%s in %d file%s", b->matches, b->matches == 1 ? "" : "es", b->n, b->n == 1 ? "" : "s");
}

batch *undo_begin(void) { return calloc(1, sizeof(batch)); }

void undo_save(batch *b, const char *path, char *old, size_t old_len, const char *text, size_t len) {
    b->files = realloc(b->files, (b->n + 1) * sizeof *b->files);
    b->files[b->n++] = (saved){ strdup(path), old, old_len, len, hash_bytes(text, len) };
    b->bytes += old_len;
}

static void push(batch *b) { // lock held
    size_t total = b->bytes;
    b->next = latest;
    latest = b;
    for (batch *p = b; p->next;) {
        if ((total += p->next->bytes) <= MAX_BYTES) { p = p->next; continue; }
        batch *old = p->next;
        total -= old->bytes;
        p->next = old->next;
        batch_free(old);
    }
}

void undo_commit(batch *b, int matches) {
    if (!b->n) { batch_free(b); return; }
    b->matches = matches;
    pthread_mutex_lock(&find.lock);
    push(b);
    notice();
    pthread_mutex_unlock(&find.lock);
}

void undo_forget(void) {
    pthread_mutex_lock(&find.lock);
    while (latest) { batch *b = latest; latest = b->next; batch_free(b); }
    asked = NULL;
    notice();
    pthread_mutex_unlock(&find.lock);
}

void undo_ask(void) {
    pthread_mutex_lock(&find.lock);
    asked = latest;
    pthread_mutex_unlock(&find.lock);
    if (asked) ipc_send("apply -1", 8);
}

static void *worker(void *arg) {
    job *j = arg;
    batch *b = j->b, *left = undo_begin();
    char msg[4300] = "";
    int n = 0, bad = 0;
    for (int i = 0; i < b->n; i++) {
        saved *f = &b->files[i];
        size_t len = 0;
        int dirty = project_modified(&j->proj, f->path);
        char *data = dirty ? NULL : file_read(f->path, &len);
        int same = data && len == f->len && hash_bytes(data, len) == f->hash;
        int ok = same && file_write(f->path, f->old, f->old_len);
        free(data);
        if (ok) continue;
        if (bad++ < 20 && n < (int)sizeof msg - 300) n += snprintf(msg + n, sizeof msg - n, "\n%.250s", f->path);
        if (!dirty && !same) continue; // edited since: nothing we could still undo
        left->files = realloc(left->files, (left->n + 1) * sizeof *left->files);
        left->files[left->n++] = *f;
        left->bytes += f->old_len;
        f->path = f->old = NULL;
    }
    if (bad) {
        char all[4600];
        ipc_send(all, snprintf(all, sizeof all, "error %d of %d files not restored, because they changed since, have unsaved edits or cannot be written:\n%s", bad, b->n, msg));
    }
    undo_commit(left, left->n); // can be tried again
    batch_free(b);
    project_free(&j->proj);
    free(j);
    search_restart();
    return NULL;
}

void undo_confirmed(project proj) {
    job *j = NULL;
    pthread_mutex_lock(&find.lock);
    if (asked && asked == latest) { // a second click finds nothing asked for
        j = malloc(sizeof *j);
        *j = (job){ latest, proj };
        latest = latest->next;
        asked = NULL;
        find.done = 0;
        notice();
    }
    pthread_mutex_unlock(&find.lock);
    if (j) start_thread(worker, j);
    else project_free(&proj);
    search_repaint();
}
