#include "run.h"
#include "os.h"
#include "search.h"

session *sessions;
workspace *workspaces;

static int empty(const workspace *w) {
    for (session *s = sessions; s; s = s->next) if (s->in == w) return 0;
    return !w->win;
}

workspace *run_in(void *win) {
    static arena all;
    workspace *w = workspaces;
    while (w && w->win != win) w = w->next;
    if (w) return w;
    for (w = workspaces; w && !empty(w); w = w->next);
    if (w) {
        arena_free(&w->p.mem);
        workspace *next = w->next;
        *w = (workspace){ .next = next };
    } else {
        w = arena_get(&all, sizeof *w);
        w->next = workspaces;
        workspaces = w;
    }
    w->win = win;
    w->told = "";
    w->p.file = w->p.problem = "";
    w->ui = (ui_state){ .hot = -1, .mx = -1, .my = -1, .repaint = sidebar_repaint_all };
    return w;
}
void run_closed(void *win) {
    for (workspace *w = workspaces; w; w = w->next) if (w->win == win) { w->win = NULL; w->id = 0; }
    if (run_typing.in && !run_typing.in->win) run_blur();
}

void run_changed(void) {
    for (workspace *w = workspaces; w; w = w->next) w->nclicks = 0; // they point to what may be gone
    sidebar_repaint_all();
}

static int count(const workspace *w, int state) { // sessions in at least that state
    int n = 0;
    for (session *s = sessions; s; s = s->next) n += s->in == w && s->state >= state;
    return n;
}

void run_marks(workspace *w, int show) {
    char *at = "";
    for (session *s = sessions; s; s = s->next) {
        if (s->in != w || s->state != S_PAUSED || s->frame >= s->nframes || !*s->frames[s->frame].path) continue;
        frame *f = &s->frames[s->frame];
        at = arena_text(&scratch, "%s%s[%s,%d,%d]", at, *at ? "," : "", json_quote(&scratch, f->path), f->line, s == w->chosen);
    }
    if (w->id) ipc_send("marks {\"window\":%d,\"show\":%d,\"running\":%d,\"at\":[%s]}", w->id, show, count(w, S_BUILDING), at);
}

static void choose(workspace *w, session *s, int show) {
    w->chosen = s;
    if (s->term && w->win) panel_show(w->win, s->term);
    run_changed();
    run_marks(w, show);
}
void run_choose(workspace *w, session *s) { choose(w, s, 0); }

void run_paused(session *s) {
    workspace *w = s->in;
    if (w->chosen != s && w->chosen && w->chosen->state == S_PAUSED) run_marks(w, 0); // do not pull someone away from it
    else choose(w, s, 1);
}

void run_over(session *not) {
    workspace *w = not->in;
    if (w->chosen == not) {
        w->chosen = NULL;
        for (session *s = sessions; s; s = s->next)
            if (s != not && s->in == w && s->state != S_ENDED && !s->only_build && (!w->chosen || s->state > w->chosen->state)) w->chosen = s;
        if (!w->chosen) w->targets_folded = 0;
    }
    run_changed();
    run_marks(w, 0);
}

void run_gone(session *s) {
    session **at = &sessions;
    while (*at && *at != s) at = &(*at)->next;
    if (*at) *at = s->next;
    run_over(s);
    arena_free(&s->target_mem);
    arena_free(&s->stop);
    arena_free(&s->values.mem);
    arena_free(&s->before.mem);
    arena_free(&s->opened.mem);
    arena_free(&s->lost.mem);
    arena mem = s->mem;
    arena_free(&mem);
}

static target *target_named(workspace *w, const char *name) {
    for (int i = 0; i < w->p.ntargets; i++) if (!strcmp(w->p.targets[i].name, name)) return &w->p.targets[i];
    return NULL;
}

// Goes to the terminal it had before, or to one of its own if a program is still running there. A build that goes on there
// is out of date, and makes room.
static void start_one(workspace *w, const target *t, int how) {
    session *s = NULL, **end = &sessions;
    char name[64];
    for (int i = 1; i < 100; i++) {
        if (i > 1 && how == HOW_BUILD) snprintf(name, sizeof name, "%.50s build", t->name);
        else snprintf(name, sizeof name, i > 1 ? "%.50s %d" : "%.50s", t->name, i);
        for (s = sessions; s && (s->in != w || strcmp(s->name, name)); s = s->next);
        if (!s || s->state == S_ENDED || s->only_build) break;
        s = NULL;
    }
    if (!s) {
        if (!(s = session_new(name, w))) { ipc_send("error There is no room for another terminal"); return; }
        while (*end) end = &(*end)->next;
        *end = s;
    }
    session_aim(s, t, how);
    session *before = w->chosen;
    session_restart(s);
    if (how != HOW_BUILD && s->state != S_ENDED && count(w, S_BUILDING) == 1) w->targets_folded = 1; // make room
    // Choosing it shows the toolbar, which moves the buttons away from the mouse: a build does without.
    if (how != HOW_BUILD && s->state != S_ENDED && (!before || before->state != S_PAUSED)) run_choose(w, s);
    else { panel_show(w->win, s->term); run_marks(w, 0); }
}

void run_build(workspace *w, const target *t) { start_one(w, t, HOW_BUILD); }

void run_target(workspace *w, const target *t, int debug) {
    snprintf(w->last, sizeof w->last, "%s", t->name);
    w->last_debug = debug;
    if (!t->nstart) { start_one(w, t, debug); return; }
    for (int i = 0; i < t->nstart; i++) {
        target *one = target_named(w, t->start[i]);
        if (one && !one->nstart) start_one(w, one, debug);
    }
    for (session *s = sessions; s; s = s->next) // the first of them, unless one is paused already
        if (s->in == w && w->chosen && w->chosen->state != S_PAUSED && s->state != S_ENDED && !strcmp(s->t.name, t->start[0])) { run_choose(w, s); break; }
}

void run_do(workspace *w, const char *what) {
    session *s = w->chosen;
    if (!s && !strcmp(what, "stop"))
        for (session *b = sessions, *next; b; b = next) { next = b->next; if (b->in == w) session_stop(b); } // builds
    if (!s) {
        target *t = target_named(w, w->last);
        int debug = t ? w->last_debug : 1;
        if (!t && w->p.ntargets) t = w->p.targets;
        if (strcmp(what, "continue") && strcmp(what, "restart")) return;
        sidebar_show_mode(w->win, MODE_RUN);
        if (t) run_target(w, t, debug);
        return;
    }
    if (!strcmp(what, "stop")) session_stop(s);
    else if (!strcmp(what, "restart")) session_restart(s);
    else if (!strcmp(what, "continue") && s->state == S_RUNNING) session_go(s, "pause");
    else session_go(s, what);
}

static setup read_setup(arena mem, json *all) {
    setup new = { .mem = mem };
    arena *a = &new.mem;
    json *list = json_get(all, "targets"), *points = json_get(all, "points");
    new.file = json_text(all, "file");
    new.problem = json_text(all, "problem");
    for (json *j = list ? list->first : NULL; j; j = j->next) {
        target t = { json_text(j, "name"), json_text(j, "cmd"), json_text(j, "dir"), json_text(j, "build"), json_text(j, "build_dir"), .problem = json_text(j, "problem") };
        json *launch = json_get(j, "launch"), *part;
        int n = 0;
        t.program = json_text(launch, "program");
        t.launch = launch && launch->raw_len > 2 ? arena_copy(a, launch->raw + 1, launch->raw_len - 2) : "";
        for (part = json_get(j, "debugger"), part = part ? part->first : NULL; part; part = part->next)
            arena_add(a, t.debugger, n) = (char *)(part->text ? part->text : "");
        arena_add(a, t.debugger, n) = NULL;
        for (part = json_get(j, "start"), part = part ? part->first : NULL; part; part = part->next)
            arena_add(a, t.start, t.nstart) = (char *)(part->text ? part->text : "");
        arena_add(a, new.targets, new.ntargets) = t;
    }
    for (json *j = points ? points->first : NULL; j; j = j->next)
        arena_add(a, new.points, new.npoints) = (breakpoint){ json_text(j, "path"), json_number(j, "line", 1), json_number(j, "on", 1), json_text(j, "condition") };
    return new;
}

static int same_points(const setup *a, const setup *b, const char *path) {
    for (int i = 0, j = 0;; i++, j++) {
        while (i < a->npoints && strcmp(a->points[i].path, path)) i++;
        while (j < b->npoints && strcmp(b->points[j].path, path)) j++;
        if (i >= a->npoints || j >= b->npoints) return i >= a->npoints && j >= b->npoints;
        breakpoint *p = &a->points[i], *q = &b->points[j];
        if (p->line != q->line || p->on != q->on || strcmp(p->condition, q->condition)) return 0;
    }
}

// Which window that is: one we know by that number, or else the one with the focus, if the plugin says that it has it.
static workspace *numbered(int id, int active) {
    workspace *known = NULL, *only = NULL;
    int n = 0;
    for (workspace *w = workspaces; w; w = w->next) {
        if (!w->win) continue;
        n++;
        only = w;
        if (w->id == id) known = w;
    }
    if (!active) return known;
    if (n != 1) for (only = workspaces; only && !(only->win && window_has_focus(only->win)); only = only->next);
    if (!only || only == known) return known;
    if (known) { known->id = 0; known->told = ""; }
    only->id = id;
    return only;
}

void *run_window(int id) {
    for (workspace *w = workspaces; w; w = w->next) if (w->win && w->id == id) return w->win;
    return NULL;
}

static void set_up(char *text) {
    arena mem = { 0 };
    char *told = arena_copy(&mem, text, strlen(text));
    json *all = json_read(&mem, text);
    workspace *w = numbered(json_number(all, "window", 0), json_number(all, "active", 0));
    if (!w || !strcmp(w->told, told)) { arena_free(&mem); return; }
    setup old = w->p;
    w->p = read_setup(mem, all);
    w->told = told;
    for (int k = 0; k < 2; k++) { // files that had some, files that have some now
        setup *from = k ? &w->p : &old;
        for (int i = 0; i < from->npoints; i++) {
            const char *path = from->points[i].path;
            int seen = 0;
            for (int j = 0; j < i && !seen; j++) seen = !strcmp(from->points[j].path, path);
            for (int j = 0; k && j < old.npoints && !seen; j++) seen = !strcmp(old.points[j].path, path);
            if (seen || same_points(&old, &w->p, path)) continue;
            for (session *s = sessions; s; s = s->next) if (s->in == w) session_breakpoints(s, path);
        }
    }
    arena_free(&old.mem);
    run_changed();
}

static int on_message(void *arg) {
    char *msg = arg;
    int id, view, at;
    if (*msg == 'D') { if (active_win) run_do(run_in(active_win), msg + 1); return 0; }
    if (*msg == 'B') {
        arena mem = { 0 };
        json *what = json_read(&mem, msg + 1);
        if (active_win) run_build(run_in(active_win), &(target){ .name = json_text(what, "name"), .build = json_text(what, "build"),
                .build_dir = json_text(what, "dir"), .cmd = "", .dir = "", .launch = "", .program = "", .problem = "" });
        arena_free(&mem);
        return 0;
    }
    if (*msg == 'V') { for (workspace *w = workspaces; w; w = w->next) if (w->id == atoi(msg + 1)) session_saved(w); return 0; }
    if (*msg != 'H') { set_up(msg + 1); return 0; }
    if (sscanf(msg + 1, "%d %d %n", &id, &view, &at) != 2) return 0;
    for (workspace *w = workspaces; w; w = w->next) if (w->id == id && w->chosen) session_hover(w->chosen, msg + 1 + at, view);
    return 0;
}

int run_is_on(void *win) { return win && count(run_in(win), S_BUILDING); }

// "G S json": the targets and breakpoints of a window. "G D what": see run_do.
// "G B json": build this. "G H window view text": what is its value. "G V window": its files are saved.
int run_message(char *m) {
    if (*m != 'G') return 0;
    if ((m[2] == 'S' || m[2] == 'B' || m[2] == 'D' || m[2] == 'H' || m[2] == 'V') && m[3] == ' ') { m[3] = m[2]; post(on_message, m + 3); }
    return 1;
}
