#include "undo.h"
#include "os.h"
#include "search.h"
#include "str.h"

enum { MAX_BYTES = 256 << 20 }; // older batches go first; the latest is always kept

typedef struct { char *path, *old; size_t old_len, len; uint64_t hash; } saved; // len, hash: what we wrote
struct batch { arena mem; saved *files; int n, matches; size_t bytes; batch *next; };
typedef struct { batch *b; project proj; } job;
static batch *latest, *asked; // guarded by find.t.lock

static void notice(void) { // lock held
    batch *b = latest;
    find.undo[0] = 0;
    if (b) snprintf(find.undo, sizeof find.undo, "Replaced %d match%s in %d file%s", b->matches, b->matches == 1 ? "" : "es", b->n, b->n == 1 ? "" : "s");
}

batch *undo_begin(void) {
    arena mem = { 0 };
    batch *b = arena_get(&mem, sizeof *b);
    b->mem = mem;
    return b;
}

static void save(batch *b, saved f) { // with copies of its text
    f.path = arena_copy(&b->mem, f.path, strlen(f.path));
    f.old = arena_copy(&b->mem, f.old, f.old_len);
    arena_add(&b->mem, b->files, b->n) = f;
    b->bytes += f.old_len;
}

void undo_save(batch *b, const char *path, const char *old, size_t old_len, const char *text, size_t len) {
    save(b, (saved){ (char *)path, (char *)old, old_len, len, hash_bytes(0, text, len) });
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
        arena_free(&old->mem);
    }
}

void undo_commit(batch *b, int matches) {
    if (!b->n) { arena_free(&b->mem); return; }
    b->matches = matches;
    pthread_mutex_lock(&find.t.lock);
    push(b);
    notice();
    pthread_mutex_unlock(&find.t.lock);
}

void undo_forget(void) {
    pthread_mutex_lock(&find.t.lock);
    while (latest) { batch *b = latest; latest = b->next; arena_free(&b->mem); }
    asked = NULL;
    notice();
    pthread_mutex_unlock(&find.t.lock);
}

void undo_ask(void) {
    pthread_mutex_lock(&find.t.lock);
    asked = latest;
    pthread_mutex_unlock(&find.t.lock);
    if (asked) ipc_send("apply -1");
}

static void *worker(void *arg) {
    job *j = arg;
    batch *b = j->b, *left = undo_begin();
    arena tmp = { 0 };
    char msg[4300] = "";
    int n = 0, bad = 0;
    for (int i = 0; i < b->n; i++) {
        saved *f = &b->files[i];
        size_t len = 0;
        int dirty = project_modified(&j->proj, f->path);
        char *data = dirty ? NULL : file_read(&tmp, f->path, &len);
        int same = data && len == f->len && hash_bytes(0, data, len) == f->hash;
        int ok = same && file_write(f->path, f->old, f->old_len);
        arena_empty(&tmp);
        if (ok) continue;
        if (bad++ < 20 && n < (int)sizeof msg - 300) n += snprintf(msg + n, sizeof msg - n, "\n%.250s", f->path);
        if (!dirty && !same) continue; // edited since: nothing we could still undo
        save(left, *f);
    }
    if (bad) {
        ipc_send("error %d of %d files not restored, because they changed since, have unsaved edits or cannot be written:\n%s", bad, b->n, msg);
    }
    undo_commit(left, left->n); // can be tried again
    arena_free(&tmp);
    arena_free(&b->mem);
    arena_free(&j->proj.mem); // and j
    search_restart();
    return NULL;
}

void undo_confirmed(project proj) {
    job *j = NULL;
    pthread_mutex_lock(&find.t.lock);
    if (asked && asked == latest) { // a second click finds nothing asked for
        j = arena_get(&proj.mem, sizeof *j);
        *j = (job){ latest, proj };
        latest = latest->next;
        asked = NULL;
        find.done = 0;
        notice();
    }
    pthread_mutex_unlock(&find.t.lock);
    if (j) start_thread(worker, j);
    else arena_free(&proj.mem);
    search_repaint();
}
