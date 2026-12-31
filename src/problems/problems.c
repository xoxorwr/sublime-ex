#include "problems.h"
#include "search.h"
#include "json.h"
#include "os.h"
#include "run.h"

typedef struct reader { // of a build that goes on
    struct reader *next;
    term *of;
    void *win;
    unsigned by;               // its bit
    int last;                  // the number of the last one, -1: do not add notes
    char dir[4096];
    reading in;
} reader;
static reader *readers;
static board *boards;

board *problems_in(void *win) {
    static arena all;
    board *b = boards;
    while (b && b->win != win) b = b->next;
    if (b) return b;
    for (b = boards; b && b->win; b = b->next);
    if (!b) {
        b = arena_get(&all, sizeof *b);
        b->next = boards;
        boards = b;
    }
    arena_free(&b->mem);
    *b = (board){ .next = b->next, .win = win, .chosen = -1, .ui = { .hot = -1, .mx = -1, .my = -1, .repaint = sidebar_repaint_all } };
    return b;
}
void problems_closed(void *win) {
    for (board *b = boards; b; b = b->next) if (b->win == win) b->win = NULL;
    for (reader *r = readers; r; r = r->next) if (r->win == win) r->win = NULL;
}

int problems_any(void *win) { board *b = win ? problems_in(win) : NULL; return b && b->errors + b->warnings; }

// The plugin marks them in the files. A list can be larger than a message, so it goes through a file.
static int telling;
static int tell(void *unused) {
    (void)unused;
    telling = 0;
    for (board *b = boards; b; b = b->next) {
        int id = b->win && b->untold ? run_in(b->win)->id : 0;
        if (!id) continue;
        char path[4096] = "";
        FILE *f = b->n ? temp_file(path, sizeof path) : NULL;
        for (int i = 0; f && i < b->n; i++) {
            problem *p = &b->all[i];
            fprintf(f, "%s[%s,%d,%d,%d,%s]", i ? ",\n" : "[", json_quote(&scratch, p->path), p->line, p->col, p->kind, json_quote(&scratch, p->text));
        }
        if (f) { fputs("]", f); fclose(f); }
        b->untold = 0;
        if (!ipc_send("problems %d %s", id, path) && *path) remove(path);
    }
    return 0;
}
static void changed(board *b) {
    b->untold = 1;
    if (!telling) after(80, tell);
    telling = 1;
    sidebar_repaint_all();
}

// Takes out what these builds found: what is still wrong, they find again.
static void forget(board *b, unsigned by) {
    int any = 0;
    for (int i = 0; i < b->n; i++) any |= (b->all[i].by & by) != 0;
    if (!any) return;
    board old = *b;
    b->mem = (arena){ 0 };
    b->all = NULL;
    b->files = NULL;
    b->n = b->nfiles = b->errors = b->warnings = 0;
    b->chosen = -1;
    int *now = arena_get(&scratch, old.n * sizeof *now); // where each one is in the new list
    for (int i = 0; i < old.n; i++) {
        problem p = old.all[i];
        now[i] = -1;
        if (p.by & by) continue;
        const char *file = old.files[p.file].path;
        int same = p.path == file, f = 0;
        while (f < b->nfiles && strcmp(b->files[f].path, file)) f++;
        if (f == b->nfiles) arena_add(&b->mem, b->files, b->nfiles) = (problem_file){ .path = arena_copy(&b->mem, file, strlen(file)), .folded = old.files[p.file].folded };
        p.file = f;
        p.path = same ? b->files[f].path : arena_copy(&b->mem, p.path, strlen(p.path));
        p.text = arena_copy(&b->mem, p.text, strlen(p.text));
        if (p.kind != P_NOTE) b->files[f].n++;
        if (p.kind == P_ERROR) b->errors++;
        else if (p.kind != P_NOTE) b->warnings++;
        if (i == old.chosen) b->chosen = b->n;
        now[i] = b->n;
        arena_add(&b->mem, b->all, b->n) = p;
    }
    for (reader *r = readers; r; r = r->next) if (r->win == b->win && r->last >= 0) r->last = now[r->last];
    if (!b->n) b->at.scroll = 0;
    arena_free(&old.mem);
    changed(b);
}

static void tidy(char *path) { // a/./b, a//b and a/x/../b: the editor knows files by their shortest name
    char *to = path;
    for (char *s = path; *s;) {
        int n = 1 + strcspn(s + 1, "/");
        if (n == 1 || (n == 2 && s[1] == '.')) {}
        else if (n == 3 && s[1] == '.' && s[2] == '.') { while (to > path && *--to != '/'); }
        else { memmove(to, s, n); to += n; }
        s += n;
    }
    *to = 0;
}

static int full_path(reader *r, const char *name, char *out, size_t size) {
    for (int i = r->in.ndirs; i >= 0; i--) {
        const char *in = i ? r->in.dirs[i - 1] : r->dir;
        if (*name == '/') snprintf(out, size, "%s", name);
        else if (*in == '/' || !i) snprintf(out, size, "%s/%s", in, name);
        else snprintf(out, size, "%s/%s/%s", r->dir, in, name);
        if (*out == '/' && path_is_file(out)) { tidy(out); return 1; }
    }
    return 0;
}

static void on_found(void *arg, const found *f) {
    reader *r = arg;
    board *b = problems_in(r->win);
    char path[8192];
    int follows = r->last >= 0 && r->last == b->n - 1;
    if (f->kind == P_COLUMN) {
        if (follows && !b->all[r->last].col) { b->all[r->last].col = f->col; changed(b); }
        return;
    }
    if ((f->kind == P_NOTE || f->kind == P_DETAIL) && !follows) return;
    if (f->kind == P_DETAIL) {
        if (b->n == MAX_PROBLEMS) return;
        problem p = { .path = b->all[r->last].path, .text = arena_copy(&b->mem, f->text, strlen(f->text)), .kind = P_NOTE, .file = b->all[r->last].file, .by = b->all[r->last].by };
        r->last = b->n;
        arena_add(&b->mem, b->all, b->n) = p;
        changed(b);
        return;
    }
    if (!full_path(r, f->path, path, sizeof path)) { r->last = -1; return; }
    for (int i = 0; i < b->n && f->kind != P_NOTE; i++) { // headers are read again for each file that includes them
        problem *p = &b->all[i];
        if (p->line == f->line && p->col == f->col && !strcmp(p->text, f->text) && !strcmp(p->path, path)) {
            do p++->by |= r->by; while (p < b->all + b->n && p->kind == P_NOTE); // its notes go with it
            r->last = -1;
            return;
        }
    }
    if (b->n == MAX_PROBLEMS) return;
    problem p = { .text = arena_copy(&b->mem, f->text, strlen(f->text)), .line = f->line, .col = f->col, .kind = f->kind, .by = r->by };
    if (f->kind == P_NOTE) { // stays with what it is about
        p.file = b->all[b->n - 1].file;
        p.by = b->all[b->n - 1].by;
        p.path = arena_copy(&b->mem, path, strlen(path));
    } else {
        while (p.file < b->nfiles && strcmp(b->files[p.file].path, path)) p.file++;
        if (p.file == b->nfiles) arena_add(&b->mem, b->files, b->nfiles) = (problem_file){ .path = arena_copy(&b->mem, path, strlen(path)) };
        p.path = b->files[p.file].path;
        b->files[p.file].n++;
        if (p.kind == P_ERROR) b->errors++; else b->warnings++;
    }
    r->last = b->n;
    arena_add(&b->mem, b->all, b->n) = p;
    changed(b);
}

// The bit of a build. In the same terminal it is the same one, with another command.
static unsigned build_bit(board *b, term *t, const char *command, const char *dir) {
    unsigned long long id = 14695981039346656037ull; // FNV-1a
    for (const char *s = command; *s; s++) id = (id ^ (unsigned char)*s) * 1099511628211ull;
    id *= 1099511628211ull;
    for (const char *s = dir; *s; s++) id = (id ^ (unsigned char)*s) * 1099511628211ull;
    int i = 0;
    while (i < b->nbuilds && b->builds[i].id != id) i++;
    for (int k = 0; k < b->nbuilds; k++) if (k != i && b->builds[k].in == t) {
        forget(b, 1u << k);
        b->builds[k].in = NULL;
    }
    if (i == MAX_BUILDS) i = id % MAX_BUILDS; // then two share a bit
    else if (i == b->nbuilds) b->nbuilds++;
    b->builds[i] = (a_build){ id, t };
    return 1u << i;
}

void problems_build(term *t, void *win, const char *command, const char *dir) {
    if (!win) return;
    problems_built(t);
    board *b = problems_in(win);
    unsigned by = build_bit(b, t, command, dir);
    forget(b, by);
    reader *r = calloc(1, sizeof *r);
    r->of = t;
    r->win = win;
    r->by = by;
    r->last = -1;
    reading_reset(&r->in);
    snprintf(r->dir, sizeof r->dir, "%s", dir);
    r->next = readers;
    readers = r;
}
void problems_built(term *t) {
    reader **at = &readers, *r;
    while (*at && (*at)->of != t) at = &(*at)->next;
    if (!(r = *at)) return;
    *at = r->next;
    free(r);
}
void problems_left(term *t) {
    problems_built(t);
    for (board *b = boards; b; b = b->next)
        for (int i = 0; i < b->nbuilds; i++) if (b->builds[i].in == t) b->builds[i].in = NULL;
}
void problems_output(term *t, const char *s, size_t n) {
    for (reader *r = readers; r; r = r->next) if (r->of == t && r->win) reading_feed(&r->in, s, n, on_found, r);
}

void problems_go(board *b, int i) {
    if (i < 0 || i >= b->n || !b->all[i].line) return;
    b->chosen = i;
    while (b->chosen && b->all[b->chosen].kind == P_NOTE) b->chosen--;
    b->reveal = 1;
    b->files[b->all[i].file].folded = 0;
    if (b->untold) tell(NULL);
    ipc_send("problem %d %d", run_in(b->win)->id, i);
    sidebar_repaint_all();
}

static int step(void *msg) {
    int by = *(char *)msg == '+' ? 1 : -1;
    if (!active_win) return 0;
    board *b = problems_in(active_win);
    if (!problems_any(active_win)) return 0;
    int i = b->chosen < 0 && by < 0 ? 0 : b->chosen;
    do i = (i + by + b->n) % b->n; while (b->all[i].kind == P_NOTE);
    problems_go(b, i);
    return 0;
}

// "B +" and "B -": to the next one, to the one before.
int problems_message(char *m) {
    if (*m != 'B' || m[1] != ' ') return 0;
    post(step, m + 2);
    return 1;
}
