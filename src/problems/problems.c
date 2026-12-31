#include "problems.h"
#include "search.h"
#include "json.h"
#include "os.h"
#include "run.h"
#include <ctype.h>
#include <strings.h>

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
    arena_free(&b->notes_mem);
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
            fprintf(f, "%s[%s,%d,%d,%d,%s,%d]", i ? ",\n" : "[", json_quote(&scratch, p->path), p->line, p->col, p->kind, json_quote(&scratch, p->text), (p->by & b->live) != 0);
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

// Adds one; what it holds is copied. head: the file it is listed under.
static int put(board *b, problem p, const char *head) {
    if (b->n == MAX_PROBLEMS) return -1;
    int f = 0;
    while (f < b->nfiles && strcmp(b->files[f].path, head)) f++;
    if (f == b->nfiles) arena_add(&b->mem, b->files, b->nfiles) = (problem_file){ .path = arena_copy(&b->mem, head, strlen(head)) };
    p.file = f;
    p.path = strcmp(p.path, head) ? arena_copy(&b->mem, p.path, strlen(p.path)) : b->files[f].path;
    p.text = arena_copy(&b->mem, p.text, strlen(p.text));
    if (p.kind != P_NOTE) b->files[f].n++;
    if (p.kind == P_ERROR) b->errors++;
    else if (p.kind != P_NOTE) b->warnings++;
    arena_add(&b->mem, b->all, b->n) = p;
    return b->n - 1;
}

// Compilers say the same in other words, and point to other columns: two words in common will do.
static int akin(const char *a, const char *b) {
    int common = 0;
    for (const char *s = a; *s;) {
        int n = 0, seen = 0;
        while (isalnum((unsigned char)s[n]) || s[n] == '_') n++;
        for (const char *t = a; n >= 4 && t < s; t++) seen |= (t == a || !isalnum((unsigned char)t[-1])) && !strncasecmp(t, s, n) && !isalnum((unsigned char)t[n]);
        for (const char *t = b; n >= 4 && !seen && *t; t++)
            if ((t == b || !isalnum((unsigned char)t[-1])) && !strncasecmp(t, s, n) && !isalnum((unsigned char)t[n])) { common++; break; }
        s += n ? n : 1;
    }
    return common >= 2;
}

// Whether it is there already; then this one found it too. Another compiler has other words for it.
static int known(board *b, const problem *p) {
    for (int i = 0; i < b->n; i++) {
        problem *q = &b->all[i];
        if (q->kind == P_NOTE || q->line != p->line || strcmp(q->path, p->path)) continue;
        int same = q->col == p->col && !strcmp(q->text, p->text);
        int alike = q->kind == p->kind && !(q->by & p->by) && (q->col == p->col || !q->col || !p->col);
        int served = q->kind == p->kind && !(q->by & b->live) != !(p->by & b->live) && akin(q->text, p->text); // by one of a server and a build
        if (!same && !alike && !served) continue;
        do q++->by |= p->by; while (q < b->all + b->n && q->kind == P_NOTE); // its notes go with it
        return 1;
    }
    return 0;
}

// Takes out what these builds found: what is still wrong, they find again. A server does not say it again, so what it
// found too stays. With a path only what is in that file, and these come in its place.
static void replace(board *b, unsigned by, const char *path, const problem *with, int nwith) {
    int any = nwith;
    for (int i = 0; i < b->n; i++) any |= (b->all[i].by & by) != 0;
    if (!any) return;
    board old = *b;
    b->mem = (arena){ 0 };
    b->all = NULL;
    b->files = NULL;
    b->n = b->nfiles = b->errors = b->warnings = 0;
    b->chosen = -1;
    int *now = arena_get(&scratch, (old.n + 1) * sizeof *now); // where each one is in the new list
    int placed = 0;
    for (int i = 0; i <= old.n; i++) {
        const char *head = i < old.n ? old.files[old.all[i].file].path : NULL;
        if (!placed && path && (!head || !strcmp(head, path))) {
            for (int k = 0; k < nwith; k++) {
                if (with[k].kind != P_NOTE && known(b, &with[k])) { while (k + 1 < nwith && with[k + 1].kind == P_NOTE) k++; continue; }
                put(b, with[k], path);
            }
            placed = 1;
        }
        if (!head) break;
        problem p = old.all[i];
        now[i] = -1;
        if ((!path || !strcmp(head, path)) && p.by & by) {
            if (by & b->live || !(p.by & b->live)) continue;
            p.by &= ~by;
        }
        if (p.kind != P_NOTE && nwith && known(b, &p)) { while (i + 1 < old.n && old.all[i + 1].kind == P_NOTE) now[++i] = -1; continue; }
        now[i] = put(b, p, head);
        if (i == old.chosen) b->chosen = now[i];
    }
    for (int i = 0; old.chosen >= 0 && b->chosen < 0 && i < b->n; i++) { // the same one again
        problem *was = &old.all[old.chosen], *p = &b->all[i];
        if (p->kind != P_NOTE && !strcmp(p->text, was->text) && !strcmp(p->path, was->path)) b->chosen = i;
    }
    for (int f = 0; f < b->nfiles; f++)
        for (int k = 0; k < old.nfiles; k++) if (!strcmp(b->files[f].path, old.files[k].path)) b->files[f].folded = old.files[k].folded;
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
    problem p = { .text = f->text, .line = f->line, .col = f->col, .kind = f->kind == P_DETAIL ? P_NOTE : f->kind, .by = r->by };
    const char *head = path;
    if (p.kind == P_NOTE) { // stays with what it is about
        p.by = b->all[r->last].by;
        head = b->files[b->all[r->last].file].path;
    }
    if (f->kind == P_DETAIL) { p.path = b->all[r->last].path; p.line = p.col = 0; }
    else if (full_path(r, f->path, path, sizeof path)) p.path = path;
    else { r->last = -1; return; }
    if (p.kind != P_NOTE && known(b, &p)) { r->last = -1; return; } // headers are read again for each file that includes them
    int at = put(b, p, head);
    if (at < 0) return;
    r->last = at;
    changed(b);
}

// The bit of a build. In the same terminal it is the same one, with another command. t: NULL for a server
static unsigned build_bit(board *b, term *t, const char *command, const char *dir) {
    unsigned long long id = 14695981039346656037ull; // FNV-1a
    for (const char *s = command; *s; s++) id = (id ^ (unsigned char)*s) * 1099511628211ull;
    id *= 1099511628211ull;
    for (const char *s = dir; *s; s++) id = (id ^ (unsigned char)*s) * 1099511628211ull;
    int i = 0;
    while (i < b->nbuilds && b->builds[i].id != id) i++;
    for (int k = 0; t && k < b->nbuilds; k++) if (k != i && b->builds[k].in == t) {
        replace(b, 1u << k, NULL, NULL, 0);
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
    replace(b, by, NULL, NULL, 0);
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

// What a language server found in a file, or without a path, that it stopped: {window, server, root, path, found}.
// Each one: [line, column, kind, text, path of a note].
static void served(json *j) {
    void *win = run_window(json_number(j, "window", 0));
    if (!win) return;
    board *b = problems_in(win);
    const char *path = json_text(j, "path");
    unsigned by = build_bit(b, NULL, json_text(j, "server"), json_text(j, "root"));
    b->live |= by;
    problem *with = NULL;
    int n = 0;
    for (json *f = json_get(j, "found") ? json_get(j, "found")->first : NULL; f; f = f->next) {
        json *at[5] = { 0 };
        int k = 0;
        for (json *v = f->first; v && k < 5; v = v->next) at[k++] = v;
        if (k < 5 || !at[3]->text || !at[4]->text) continue;
        arena_add(&scratch, with, n) = (problem){ .path = *at[4]->text ? at[4]->text : path, .text = at[3]->text, .line = at[0]->number, .col = at[1]->number, .kind = at[2]->number, .by = by };
    }
    replace(b, by, *path ? path : NULL, with, n);
}
// What is wrong with the servers of a window: {window, notes}.
static void noted(json *j) {
    void *win = run_window(json_number(j, "window", 0));
    if (!win) return;
    board *b = problems_in(win);
    arena_free(&b->notes_mem);
    b->notes = NULL;
    b->nnotes = 0;
    for (json *t = json_get(j, "notes") ? json_get(j, "notes")->first : NULL; t; t = t->next)
        if (t->text) arena_add(&b->notes_mem, b->notes, b->nnotes) = arena_copy(&b->notes_mem, t->text, strlen(t->text));
    sidebar_repaint_all();
}
static int from_file(void *msg) { // it can be longer than a message
    char *path = (char *)msg + 2;
    arena mem = { 0 };
    size_t len;
    char *text = file_read(&mem, path, &len);
    remove(path);
    json *j = text ? json_read(&mem, text) : NULL;
    if (*(char *)msg == 'L') served(j);
    else noted(j);
    arena_free(&mem);
    return 0;
}

// "B +" and "B -": to the next one, to the one before. "B L file": see served. "B N file": see noted.
int problems_message(char *m) {
    if (*m != 'B' || m[1] != ' ') return 0;
    post(m[2] == 'L' || m[2] == 'N' ? from_file : step, m + 2);
    return 1;
}
