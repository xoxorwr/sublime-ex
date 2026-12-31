#include "problems.h"
#include "search.h"
#include "json.h"
#include "os.h"
#include "run.h"

typedef struct reader { // of a build that goes on
    struct reader *next;
    term *of;
    void *win;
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

static void start_over(board *b) {
    if (!b->n) return;
    arena_empty(&b->mem);
    b->all = NULL;
    b->files = NULL;
    b->n = b->nfiles = b->errors = b->warnings = 0;
    b->chosen = -1;
    b->at.scroll = 0;
    for (reader *r = readers; r; r = r->next) if (r->win == b->win) r->last = -1;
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
        problem p = { .path = b->all[r->last].path, .text = arena_copy(&b->mem, f->text, strlen(f->text)), .kind = P_NOTE, .file = b->all[r->last].file };
        r->last = b->n;
        arena_add(&b->mem, b->all, b->n) = p;
        changed(b);
        return;
    }
    if (!full_path(r, f->path, path, sizeof path)) { r->last = -1; return; }
    for (int i = 0; i < b->n && f->kind != P_NOTE; i++) { // headers are read again for each file that includes them
        problem *p = &b->all[i];
        if (p->line == f->line && p->col == f->col && !strcmp(p->text, f->text) && !strcmp(p->path, path)) { r->last = -1; return; }
    }
    if (b->n == MAX_PROBLEMS) return;
    problem p = { .text = arena_copy(&b->mem, f->text, strlen(f->text)), .line = f->line, .col = f->col, .kind = f->kind };
    if (f->kind == P_NOTE) { // stays with what it is about
        p.file = b->all[b->n - 1].file;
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

void problems_build(term *t, void *win, const char *dir) {
    if (!win) return;
    problems_built(t);
    board *b = problems_in(win);
    if (!b->building++) start_over(b);
    reader *r = calloc(1, sizeof *r);
    r->of = t;
    r->win = win;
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
    if (r->win) problems_in(r->win)->building--;
    *at = r->next;
    free(r);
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
