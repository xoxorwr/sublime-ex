#include "run.h"
#include "os.h"
#include "search.h"
#include <math.h>

enum { PAD = 10, BAR = 36, BASE = 22, STEP = 16, NAME = 18 }; // rows: icons at BASE and STEP more for each level, names NAME after them
enum { C_NONE, C_FOLD, C_EDIT, C_RUN, C_DEBUG, C_DO, C_SESSION, C_THREAD, C_FRAME, C_VAR, C_POINT, C_POINT_ON, C_POINT_EDIT, C_POINT_REMOVE, C_WATCH, C_UNWATCH, C_FIELD };
static workspace *in; // the window that is drawn or clicked
static int sessions_folded, vars_folded, watch_folded, points_folded;

static int click(int what, const void *p, int n) {
    if (in->nclicks == UI_AREAS) return -1;
    in->clicks[in->nclicks].what = what;
    in->clicks[in->nclicks].p = (void *)p;
    in->clicks[in->nclicks].n = n;
    return in->nclicks++;
}

typedef struct { void *ctx; sidebar *s; double y, top, end, width; } list; // where the next row goes

typedef struct { rect r; double ty, right; int seen, hot; } row;
static row next_row(list *l, int id, int selected, const char *tip) {
    row w = { .r = { 0, l->y, l->width - 6, l->y + ROW_H }, .right = l->width - 12 };
    l->y += ROW_H;
    w.seen = w.r.t >= l->top && w.r.b <= l->end;
    if (!w.seen) return w;
    w.hot = ui_hot(w.r);
    w.ty = floor(w.r.t + (ROW_H - shape(l->s->font, "Ag")->h) / 2);
    if (selected) fill(l->ctx, w.r, l->s->c.row);
    else if (w.hot && id >= 0) fill(l->ctx, w.r, l->s->c.hover);
    ui_area(w.r, id, tip);
    return w;
}
static void guides(list *l, const row *w, double x) { // under what a row at x is part of
    for (double g = BASE; w->seen && g < x; g += STEP) fill(l->ctx, (rect){ g + 7, w->r.t, g + 8, w->r.b }, l->s->c.guide);
}
static void row_icon(list *l, const row *w, int id, double x, uint32_t c) {
    if (w->seen) icon(l->ctx, id, x, w->r.t + (ROW_H - ICON_SIZE) / 2, c);
}
static double row_text(list *l, const row *w, const char *s, double x, uint32_t c) { // returns where it ends
    if (!w->seen || x >= w->right) return x;
    char *fit = ui_shorten(l->s->font, s, w->right - x);
    text(l->ctx, l->s->font, fit, x, w->ty, c);
    return x + ui_width(l->s->font, fit);
}
static void row_end(list *l, row *w, const char *s, uint32_t c) { // at the right
    if (!w->seen) return;
    double x = floor(w->right - ui_width(l->s->font, s));
    text(l->ctx, l->s->font, s, x, w->ty, c);
    w->right = x - 8;
}
static void row_button(list *l, row *w, int icon_id, int id, const char *tip) {
    if (!w->seen) return;
    ui_button(l->ctx, &l->s->k, (rect){ w->right - 20, w->r.t + 1, w->right + 2, w->r.b - 1 }, icon_id, id, tip, 0);
    w->right -= 24;
}

static row heading(list *l, const char *name, int *folded) {
    if (folded != &in->targets_folded && l->y >= l->top && l->y < l->end) fill(l->ctx, (rect){ 0, l->y, l->width, l->y + 1 }, l->s->c.guide);
    l->y += 4;
    row w = next_row(l, -1, 0, NULL);
    if (!w.seen) { l->y += 2; return w; }
    ui_area(w.r, click(C_FOLD, folded, 0), NULL);
    icon(l->ctx, *folded ? ICON_RIGHT : ICON_DOWN, 6, w.r.t + (ROW_H - ICON_SIZE) / 2, l->s->c.dim);
    text(l->ctx, l->s->bold, name, 6 + NAME, floor(w.r.t + (ROW_H - shape(l->s->bold, name)->h) / 2), l->s->c.dim);
    l->y += 2;
    return w;
}
static void note(list *l, const char *s, uint32_t c) { // as many lines as it needs
    char *copy = arena_copy(&scratch, s, strlen(s)), *save, *line = "";
    for (char *word = strtok_r(copy, " ", &save);; word = strtok_r(NULL, " ", &save)) {
        char *more = word ? arena_text(&scratch, "%s%s%s", line, *line ? " " : "", word) : NULL;
        if (more && (!*line || ui_width(l->s->font, more) < l->width - BASE - NAME - PAD)) { line = more; continue; }
        row w = next_row(l, -1, 0, NULL);
        row_text(l, &w, line, BASE + NAME, c);
        if (!word) return;
        line = word;
    }
}

static const char *base(const char *path) { const char *s = strrchr(path, '/'); return s ? s + 1 : path; }

static void draw_targets(list *l) {
    palette *c = &l->s->c;
    setup *p = &in->p;
    row h = heading(l, "Targets", &in->targets_folded);
    row_button(l, &h, p->ntargets ? ICON_EDIT : ICON_PLUS, click(C_EDIT, NULL, 0), p->ntargets ? "Edit the Project File" : "Add a Target to the Project File");
    if (in->targets_folded) return;
    if (*p->problem) note(l, p->problem, c->git_conflict);
    else if (!p->ntargets) note(l, "None yet. Add one with +.", c->dim);
    for (int i = 0; i < p->ntargets; i++) {
        target *t = &p->targets[i];
        const char *what = t->cmd;
        for (int k = 0; k < t->nstart; k++) what = k ? arena_text(&scratch, "%s + %s", what, t->start[k]) : t->start[0];
        row w = next_row(l, click(C_NONE, NULL, 0), 0, NULL);
        row_button(l, &w, ICON_BUG, click(C_DEBUG, t, 0), "Debug");
        row_button(l, &w, ICON_PLAY, click(C_RUN, t, 0), "Run");
        row_text(l, &w, what, row_text(l, &w, t->name, BASE + NAME, c->fg) + 8, c->dim);
    }
}

static const char *state_name(const session *s) {
    return s->stopping ? "stopping" : s->state == S_BUILDING ? "building" : s->state == S_STARTING ? "starting" : s->state == S_PAUSED ? "paused" : "running";
}

// Without the module, if that is the name of the file, which is next to it: game.app.App.tick in app.d is App.tick.
static const char *in_file(const char *name, const char *file) {
    int stem = strcspn(file, "."), end = strcspn(name, "(!<: ");
    for (const char *s = name; s < name + end; s += strcspn(s, ".") + 1)
        if (!strncmp(s, file, stem) && s[stem] == '.' && s + stem < name + end) return s + stem + 1;
    return name;
}

static void draw_frames(list *l, session *s, double x) {
    for (int i = 0; i < s->nframes; i++) {
        frame *f = &s->frames[i];
        double at = x;
        if (!*f->path) { // those in a row are behind one line
            int first = i, last = i, chosen = 0;
            while (first && !*s->frames[first - 1].path) first--;
            while (last + 1 < s->nframes && !*s->frames[last + 1].path) last++;
            chosen = s->frame >= first && s->frame <= last;
            int open = chosen ? !in->chosen_folded : in->hidden_open;
            if (i == first) {
                row w = next_row(l, click(C_FOLD, chosen ? &in->chosen_folded : &in->hidden_open, 0), chosen && !open, NULL);
                guides(l, &w, x);
                row_icon(l, &w, open ? ICON_DOWN : ICON_RIGHT, x, l->s->c.dim);
                row_text(l, &w, arena_text(&scratch, "%d without source", last - first + 1), x + NAME, l->s->c.dim);
            }
            if (!open) { i = last; continue; }
            at += STEP;
        }
        row w = next_row(l, click(C_FRAME, s, i), i == s->frame, arena_text(&scratch, "%s  %s", f->name, f->path));
        guides(l, &w, at);
        const char *file = base(f->path);
        char *where = *file ? arena_text(&scratch, "%s:%d", file, f->line) : "";
        const char *name = in_file(f->name, file);
        double room = w.right - at - NAME - 8 - ui_width(l->s->font, where);
        if (room >= fmin(ui_width(l->s->font, name), 90)) row_end(l, &w, where, l->s->c.dim); // the name matters more
        row_text(l, &w, name, at + NAME, *file ? l->s->c.fg : l->s->c.dim);
    }
}

static void draw_sessions(list *l) {
    palette *c = &l->s->c;
    heading(l, "Sessions", &sessions_folded);
    if (sessions_folded) return;
    for (session *s = sessions; s; s = s->next) {
        if (s->in != in || s->state == S_ENDED) continue;
        row w = next_row(l, click(C_SESSION, s, 0), s == in->chosen && !s->nframes, s->state == S_PAUSED && *s->reason ? s->reason : NULL);
        row_icon(l, &w, ICON_DOT, BASE, s->state == S_PAUSED ? c->git_changed : c->git_new);
        row_end(l, &w, state_name(s), c->dim);
        row_text(l, &w, s->name, BASE + NAME, c->fg);
        if (s != in->chosen || s->state != S_PAUSED) continue;
        if (s->nthreads < 2) { draw_frames(l, s, BASE + STEP); continue; }
        for (int i = 0; i < s->nthreads; i++) {
            thread *t = &s->threads[i];
            int on = t->id == s->thread;
            row h = next_row(l, click(C_THREAD, s, t->id), 0, NULL);
            guides(l, &h, BASE + STEP);
            row_icon(l, &h, on && !in->frames_folded ? ICON_DOWN : ICON_RIGHT, BASE + STEP, c->dim);
            row_end(l, &h, arena_text(&scratch, "#%d", i + 1), c->dim);
            row_text(l, &h, t->name, BASE + STEP + NAME, on ? c->fg : c->dim);
            if (on && !in->frames_folded) draw_frames(l, s, BASE + 2 * STEP);
        }
    }
}

static void draw_field(list *l, const char *hint) {
    row w = { .r = { BASE + 12, l->y, l->width - 12, l->y + BOX_H } };
    l->y += BOX_H + 2;
    if (w.r.t >= l->top && w.r.b <= l->end) field_draw(l->ctx, &l->s->k, &run_typing.f, w.r, 0, hint, 1, click(C_FIELD, NULL, 0));
}

// A pointer to something known: that is worth more than the address.
static const char *worth(const char *value) {
    const char *s = value;
    if (strncmp(s, "0x", 2)) return value;
    s += 2 + strspn(s + 2, "0123456789abcdefABCDEF");
    return *s == ' ' && s[1] ? s + 1 : value;
}

static void draw_vars(list *l, var *v, double x, int top) { // top: 1 for groups, 2 for what is watched
    palette *c = &l->s->c;
    for (; v; v = v->next) {
        if (v->plain) { draw_vars(l, v->kids, x, 0); continue; }
        const char *full = *v->value ? arena_text(&scratch, "%s = %s  %s", v->name, v->value, v->type) : NULL;
        row w = next_row(l, click(C_VAR, v, 0), 0, NULL);
        if (w.seen) {
            guides(l, &w, x);
            if (v->ref) row_icon(l, &w, v->open ? ICON_DOWN : ICON_RIGHT, x, c->dim);
            int opened = v->open && v->kids; // its parts are below, so only say what it is
            const char *value = opened ? "" : worth(v->value);
            double at = row_text(l, &w, v->name, x + NAME, top == 1 ? c->dim : c->fg) + 8, wide = ui_width(l->s->font, value);
            // Pointed at, a watched one has buttons there.
            if ((w.hot ? top != 2 : opened) && at + wide + 8 + ui_width(l->s->font, v->type) < w.right) { row_end(l, &w, v->type, c->dim); full = opened ? full : NULL; }
            if (v->changed && *value && at < w.right) fill(l->ctx, (rect){ at - 2, w.r.t + 2, fmin(at + wide, w.right) + 2, w.r.b - 2 }, c->match);
            row_text(l, &w, value, at, v->changed ? c->fg : c->git_new);
            if (full) ui_area(w.r, in->nclicks - 1, full);
        }
        if (v->open) draw_vars(l, v->kids, x + STEP, 0);
    }
}

static void draw_watches(list *l) {
    palette *c = &l->s->c;
    int typed = run_typing.in == in && run_typing.what == T_WATCH ? run_typing.watch : -1;
    row h = heading(l, "Watch", &watch_folded);
    if (in->nwatches < MAX_WATCHES) row_button(l, &h, ICON_PLUS, click(C_WATCH, NULL, in->nwatches), "Add an Expression");
    if (watch_folded) return;
    var *v = in->chosen && in->chosen->state == S_PAUSED ? in->chosen->watched : NULL;
    for (int i = 0; i < in->nwatches; i++) {
        double y = l->y;
        if (i == typed) draw_field(l, "Expression");
        else if (v) {
            var one = *v;
            one.next = NULL;
            draw_vars(l, &one, BASE, 2); // its click is for v itself:
            for (int k = 0; k < in->nclicks; k++) if (in->clicks[k].p == &one) in->clicks[k].p = v;
        } else {
            row w = next_row(l, click(C_WATCH, NULL, i), 0, NULL);
            row_text(l, &w, in->watches[i], BASE + NAME, c->dim);
        }
        if (v) v = v->next;
        row w = { .r = { 0, y, l->width - 6, y + ROW_H }, .right = l->width - 12, .seen = y >= l->top && y + ROW_H <= l->end };
        if (i == typed || !w.seen || !ui_hot(w.r)) continue;
        fill(l->ctx, (rect){ w.right - 50, w.r.t, w.r.r, w.r.b }, c->hover);
        row_button(l, &w, ICON_CLOSE, click(C_UNWATCH, NULL, i), "Remove");
        row_button(l, &w, ICON_EDIT, click(C_WATCH, NULL, i), "Edit");
    }
    if (typed == in->nwatches) draw_field(l, "Expression");
}

static void draw_points(list *l) {
    palette *c = &l->s->c;
    heading(l, "Breakpoints", &points_folded);
    if (points_folded) return;
    if (!in->p.npoints) note(l, "Click next to a line number to add one.", c->dim);
    for (int i = 0; i < in->p.npoints; i++) {
        breakpoint *p = &in->p.points[i];
        int asked = 0, lost = 0; // by all programs?
        for (session *s = sessions; s; s = s->next) if (s->in == in && s->ready) { asked++; lost += session_lost(s, p); }
        lost = p->on && asked && lost == asked;
        if (run_typing.in == in && run_typing.what == T_CONDITION && run_typing.line == p->line && !strcmp(run_typing.path, p->path)) { draw_field(l, "Stop only if, e.g. n == 3"); continue; }
        row w = next_row(l, click(C_POINT, p, 0), 0, lost ? "The debugger found no code here" : p->path);
        if (w.hot) {
            row_button(l, &w, ICON_CLOSE, click(C_POINT_REMOVE, p, 0), "Remove");
            row_button(l, &w, ICON_EDIT, click(C_POINT_EDIT, p, 0), "Condition");
        }
        rect dot = { BASE - 2, w.r.t, BASE + NAME, w.r.b };
        if (w.seen) ui_area(dot, click(C_POINT_ON, p, 0), p->on ? "Turn Off" : "Turn On");
        row_icon(l, &w, p->on && !lost ? ICON_DOT : ICON_RING, BASE, p->on ? c->git_conflict : c->dim);
        double x = row_text(l, &w, arena_text(&scratch, "%s:%d", base(p->path), p->line), BASE + NAME, p->on ? c->fg : c->dim);
        row_text(l, &w, p->condition, x + 8, c->dim);
    }
}

static double draw_bar(sidebar *s, void *ctx, double width) {
    int paused = in->chosen->state == S_PAUSED, running = in->chosen->state == S_RUNNING && in->chosen->debug;
    int step = paused ? 0 : UI_DISABLED;
    struct { int icon; const char *what, *tip; int flags; } all[] = {
        { running ? ICON_PAUSE : ICON_CONTINUE, "continue", running ? "Pause (F5)" : "Continue (F5)", paused || running ? 0 : UI_DISABLED },
        { ICON_OVER, "next", "Step Over (F10)", step }, { ICON_INTO, "stepIn", "Step Into (F11)", step },
        { ICON_OUT, "stepOut", "Step Out (Shift+F11)", step }, { ICON_RESTART, "restart", "Restart (Ctrl+Shift+F5)", 0 },
        { ICON_STOP, "stop", "Stop (Shift+F5)", 0 },
    };
    double x = PAD - 4, y = STRIP_H + 7, step_w = fmin(25, floor((width - PAD) / 6));
    for (int i = 0; i < 6; i++, x += step_w) ui_button(ctx, &s->k, (rect){ x, y, x + 22, y + 22 }, all[i].icon, click(C_DO, all[i].what, 0), all[i].tip, all[i].flags);
    char *name = ui_shorten(s->font, in->chosen->name, fmax(0, width - PAD - x - 8));
    text(ctx, s->font, name, floor(width - PAD - ui_width(s->font, name)), floor(y + (22 - shape(s->font, "Ag")->h) / 2), s->c.dim);
    fill(ctx, (rect){ 0, STRIP_H + BAR - 1, width, STRIP_H + BAR }, s->c.guide);
    return STRIP_H + BAR;
}

void run_draw(sidebar *s, void *ctx, double width, double height) {
    in = run_in(s->win);
    in->nclicks = 0;
    ui_begin(&in->ui);
    double top = in->chosen ? draw_bar(s, ctx, width) : STRIP_H;
    in->shown = height - top;
    in->scroll = fmax(0, fmin(in->scroll, in->content - in->shown));
    list l = { ctx, s, top - in->scroll, top, height, width };
    int any = 0;
    for (session *o = sessions; o; o = o->next) any |= o->in == in && o->state != S_ENDED;
    draw_targets(&l);
    if (any) draw_sessions(&l);
    if (in->chosen && in->chosen->debug) {
        heading(&l, "Variables", &vars_folded);
        var *v = in->chosen->vars;
        if (vars_folded) {}
        else if (in->chosen->state != S_PAUSED) note(&l, "Pause to see them", s->c.dim);
        else draw_vars(&l, v, BASE, 1);
    }
    if (in->nwatches || (in->chosen && in->chosen->debug)) draw_watches(&l);
    draw_points(&l);
    double before = in->content;
    in->content = l.y + in->scroll - top + 6;
    if (in->scroll > fmax(0, in->content - in->shown) && before != in->content) sidebar_repaint_all(); // it got shorter
    if (in->content > in->shown) {
        double len = fmax(in->shown * in->shown / in->content, 16), at = top + (in->shown - len) * in->scroll / (in->content - in->shown);
        fill(ctx, (rect){ width - 5, at, width - 2, at + len }, s->c.thumb);
    }
    ui_tooltip(ctx, &s->k, width, height);
}

void run_click(void *win, double x, double y, mouse_event m) {
    in = run_in(win);
    int id = ui_at(&in->ui, x, y);
    ui_press(&in->ui);
    if (id < 0 || id >= in->nclicks || m.button != B_LEFT) { run_blur(); return; }
    if (in->clicks[id].what == C_FIELD) { field_press(&run_typing.f, x, m.mods & M_SHIFT); return; }
    run_blur();
    void *p = in->clicks[id].p;
    int n = in->clicks[id].n;
    breakpoint *b = p;
    switch (in->clicks[id].what) {
    case C_FOLD: *(int *)p ^= 1; break;
    case C_EDIT: ipc_send("targets"); break;
    case C_RUN: run_target(in, p, 0); break;
    case C_DEBUG: run_target(in, p, 1); break;
    case C_DO: run_do(in, p); break;
    case C_SESSION: run_choose(in, p); run_marks(in, 1); break;
    case C_THREAD:
        if (in->chosen->thread == n) in->frames_folded ^= 1;
        else { in->frames_folded = 0; session_thread(p, n); }
        break;
    case C_FRAME: session_frame(p, n); run_marks(in, 1); break;
    case C_VAR: session_open(in->chosen, p); break;
    case C_POINT: ipc_send("open 0 %d 1 %s", b->line, b->path); break;
    case C_POINT_ON: ipc_send("point toggle %d %s", b->line, b->path); break;
    case C_POINT_EDIT: run_type(in, T_CONDITION, 0, b); break;
    case C_WATCH: watch_folded = 0; run_type(in, T_WATCH, n, NULL); break;
    case C_UNWATCH: run_unwatch(in, n); break;
    case C_POINT_REMOVE: ipc_send("point remove %d %s", b->line, b->path); break;
    }
    run_changed();
}

void run_wheel(void *win, event *e) {
    in = run_in(win);
    in->scroll = fmax(0, fmin(in->scroll + event_wheel(e) * 3 * ROW_H, in->content - in->shown));
}
