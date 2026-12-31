#include "git.h"
#include "os.h"
#include "search.h"

enum { MAX_REPOS = 16 };
typedef struct { char *path, letter; } entry;

char git_letter(const char *xy) {
    char x = xy[0], y = xy[1];
    if (x == '?') return 'U'; // untracked
    if (x == 'U' || y == 'U' || (x == y && (x == 'A' || x == 'D'))) return '!'; // conflict
    if (x == 'A' || x == 'R') return x;
    return y == 'D' || (y == ' ' && x == 'D') ? 'D' : 'M';
}

static int by_path(const void *a, const void *b) { return strcmp(((const entry *)a)->path, ((const entry *)b)->path); }

// Cuts path down to the folder that holds .git. Returns 0 if there is none.
static int repo_of(char *path) {
    char probe[4200];
    for (char *slash; (slash = strrchr(path, '/')) && slash != path;) {
        *slash = 0;
        if (snprintf(probe, sizeof probe, "%s/.git", path) < (int)sizeof probe && path_exists(probe)) return 1;
    }
    return 0;
}

static process *running; // guarded by find.t.lock

void git_cancel(void) {
    if (running) process_kill(running);
    running = NULL;
}

static int read_repo(arena *a, int gen, const char *root, entry **list, int n) {
    static char *const cmd[] = { "git", "--no-optional-locks", "-c", "core.fsmonitor=false", "status", "--porcelain=v1", "-z",
                                 "--untracked-files=all", NULL };
    size_t len = 0;
    pthread_mutex_lock(&find.t.lock);
    process *p = gen == find.gen ? process_start(a, cmd, root) : NULL;
    if (p) running = p;
    pthread_mutex_unlock(&find.t.lock);
    if (!p) return n;
    char *text = process_read(a, p, &len);
    pthread_mutex_lock(&find.t.lock);
    if (running == p) running = NULL;
    pthread_mutex_unlock(&find.t.lock);
    process_wait(p);
    for (char *s = text; s && s + 3 < text + len; s += strlen(s) + 1) { // "XY path", zero ended
        entry e = { arena_text(a, "%s/%s", root, s + 3), git_letter(s) };
        arena_add(a, *list, n) = e;
        if (*s == 'R' || *s == 'C') s += strlen(s) + 1; // followed by the old name
    }
    return n;
}

void git_mark(int gen) {
    arena mem = { 0 };
    char *roots[MAX_REPOS], *last = NULL;
    int nroots = 0, n = 0;
    entry *list = NULL;
    pthread_mutex_lock(&find.t.lock);
    for (int i = 0; gen == find.done && i < find.t.r.nfiles && nroots < MAX_REPOS; i++) {
        const char *path = find.t.r.files[i].path;
        int k = 0, len = strrchr(path, '/') - path;
        if (last && (int)strlen(last) == len && !strncmp(last, path, len)) continue; // same folder
        last = arena_copy(&mem, path, len);
        char *dir = arena_copy(&mem, path, strlen(path));
        if (!repo_of(dir)) continue;
        while (k < nroots && strcmp(roots[k], dir)) k++;
        if (k == nroots) roots[nroots++] = dir;
    }
    pthread_mutex_unlock(&find.t.lock);
    for (int i = 0; i < nroots; i++) n = read_repo(&mem, gen, roots[i], &list, n);
    if (n) qsort(list, n, sizeof *list, by_path);
    pthread_mutex_lock(&find.t.lock);
    for (int i = 0; n && gen == find.done && i < find.t.r.nfiles; i++) {
        entry key = { .path = find.t.r.files[i].path }, *e = bsearch(&key, list, n, sizeof *list, by_path);
        find.t.r.files[i].git = e ? e->letter : 0;
    }
    pthread_mutex_unlock(&find.t.lock);
    arena_free(&mem);
}
