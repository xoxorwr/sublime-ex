#include "run.h"
#include "os.h"
#include "search.h"
#include <math.h>

enum { BAR = 36, HEAD = 26, TAB = 33, EDGE = 3 };
enum { C_NONE, C_FOLD, C_EDIT, C_BUILD, C_RUN, C_DEBUG, C_DO, C_SESSION, C_THREAD, C_FRAME, C_VAR, C_POINT, C_POINT_ON, C_POINT_EDIT, C_POINT_REMOVE, C_WATCH, C_UNWATCH, C_FIELD };
static workspace *in; // the window that is drawn or clicked
static double started; // a target, with a click
static int vars_folded, watch_folded, calls_folded, points_folded;

static int click(int what, const void *p, int n) {
    if (in->nclicks == UI_AREAS) return -1;
    in->clicks[in->nclicks].what = what;
    in->clicks[in->nclicks].p = (void *)p;
    in->clicks[in->nclicks].n = n;
    return in->nclicks++;
}

// The title of a section, on a line, to fold it. What is in the section goes between this and section_end.
// note: at the end of the line, or NULL; tip: of a button there, or NULL.
static void section(list *l, const char *name, int *folded, const char *note, int button, int id, const char *tip) {
    palette *c = &l->s->c;
    row w = { .r = { 0, l->y, l->width, l->y + HEAD }, .right = l->width - 12 };
    l->y += HEAD;
    w.seen = w.r.t >= l->top && w.r.b <= l->end;
    if (!w.seen) return;
    w.hot = ui_hot(w.r);
    w.ty = floor(w.r.t + (HEAD - shape(l->s->font, "Ag")->h) / 2);
    ui_area(w.r, click(C_FOLD, folded, 0), NULL);
    icon(l->ctx, *folded ? ICON_RIGHT : ICON_DOWN, 4, w.r.t + (HEAD - ICON_SIZE) / 2, w.hot ? c->fg : c->dim);
    text(l->ctx, l->s->bold, name, 4 + NAME, floor(w.r.t + (HEAD - shape(l->s->bold, name)->h) / 2), w.hot ? c->fg : c->dim);
    double x = ceil(4 + NAME + ui_width(l->s->bold, name)) + 10, y = floor(w.r.t + HEAD / 2);
    if (tip) row_button(l, &w, button, id, tip);
    if (note && w.right - x > 40) row_end(l, &w, ui_shorten(l->s->font, note, w.right - x), c->fg);
    if (x < w.right) fill(l->ctx, (rect){ x, y, w.right, y + 1 }, c->guide);
}
static void section_end(list *l) { l->y += 10; }

static int builds(const target *t) {
    for (session *s = sessions; s; s = s->next)
        if (s->in == in && s->only_build && s->state != S_ENDED && !strcmp(s->t.name, t->name)) return 1;
    return 0;
}
static void draw_targets(list *l) {
    palette *c = &l->s->c;
    setup *p = &in->p;
    section(l, "Targets", &in->targets_folded, NULL, p->ntargets ? ICON_EDIT : ICON_PLUS, click(C_EDIT, NULL, 0), p->ntargets ? "Edit the Project File" : "Add a Target to the Project File");
    if (in->targets_folded) return;
    if (*p->problem) row_note(l, p->problem, c->git_conflict);
    else if (!p->ntargets) row_note(l, "None yet. Add one with +.", c->dim);
    for (int i = 0; i < p->ntargets; i++) {
        target *t = &p->targets[i];
        const char *what = t->cmd;
        for (int k = 0; k < t->nstart; k++) what = k ? arena_text(&scratch, "%s + %s", what, t->start[k]) : t->start[0];
        row w = row_next(l, click(C_NONE, NULL, 0), 0, NULL);
        row_button(l, &w, ICON_BUG, click(C_DEBUG, t, 0), "Debug");
        row_button(l, &w, ICON_PLAY, click(C_RUN, t, 0), "Run");
        if (*t->build) row_button(l, &w, ICON_BUILD, click(C_BUILD, t, 0), "Build");
        if (builds(t)) what = "building";
        row_text(l, &w, what, row_text(l, &w, t->name, BASE + NAME, c->fg) + 8, c->dim);
    }
    section_end(l);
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

static void draw_frames(list *l, session *s, const stop *p, double x) {
    for (int i = 0; i < p->nframes; i++) {
        frame *f = &p->frames[i];
        double at = x;
        if (!*f->path) { // those in a row are behind one line
            int first = i, last = i, chosen = 0;
            while (first && !*p->frames[first - 1].path) first--;
            while (last + 1 < p->nframes && !*p->frames[last + 1].path) last++;
            chosen = p->frame >= first && p->frame <= last;
            int open = chosen ? !in->chosen_folded : in->hidden_open;
            if (i == first) {
                row w = row_next(l, click(C_FOLD, chosen ? &in->chosen_folded : &in->hidden_open, 0), chosen && !open, NULL);
                row_guides(l, &w, x);
                row_icon(l, &w, open ? ICON_DOWN : ICON_RIGHT, x, l->s->c.dim);
                row_text(l, &w, arena_text(&scratch, "%d without source", last - first + 1), x + NAME, l->s->c.dim);
            }
            if (!open) { i = last; continue; }
            at += STEP;
        }
        row w = row_next(l, click(C_FRAME, s, i), i == p->frame, arena_text(&scratch, "%s  %s", f->name, f->path));
        row_guides(l, &w, at);
        if (i == p->frame) row_icon(l, &w, ICON_GO, at, l->s->c.git_changed);
        const char *file = row_file(f->path);
        char *where = *file ? arena_text(&scratch, "%s:%d", file, f->line) : "";
        const char *name = in_file(f->name, file);
        double room = w.right - at - NAME - 8 - ui_width(l->s->font, where);
        if (room >= fmin(ui_width(l->s->font, name), 90)) row_end(l, &w, where, l->s->c.dim); // the name matters more
        row_text(l, &w, name, at + NAME, *file || i == p->frame ? l->s->c.fg : l->s->c.dim);
    }
}

static void draw_calls(list *l) {
    session *s = in->chosen;
    const stop *p = session_shown(s);
    section(l, "Call Stack", &calls_folded, p->returned ? arena_text(&scratch, "%s returned", p->returned) : NULL, 0, 0, NULL);
    if (calls_folded) return;
    if (!p->nframes && s->state != S_PAUSED) row_note(l, "Pause to see it", l->s->c.dim);
    if (p->nthreads < 2) draw_frames(l, s, p, BASE);
    else for (int i = 0; i < p->nthreads; i++) {
        thread *t = &p->threads[i];
        int on = t->id == p->thread;
        row w = row_next(l, click(C_THREAD, s, t->id), 0, NULL);
        row_icon(l, &w, on && !in->frames_folded ? ICON_DOWN : ICON_RIGHT, BASE, l->s->c.dim);
        row_end(l, &w, arena_text(&scratch, "#%d", i + 1), l->s->c.dim);
        row_text(l, &w, t->name, BASE + NAME, on ? l->s->c.fg : l->s->c.dim);
        if (on && !in->frames_folded) draw_frames(l, s, p, BASE + STEP);
    }
    section_end(l);
}

// The programs, as tabs. Returns where they end.
static double draw_tabs(sidebar *s, void *ctx, double y, double width) {
    palette *c = &s->c;
    double x = ROW_PAD - 4;
    int n = 0;
    for (session *o = sessions; o; o = o->next) {
        if (o->in != in || o->state == S_ENDED) continue;
        n++;
        int paused = o->state == S_PAUSED, plain = paused || o->state == S_RUNNING;
        const char *name = !plain || o->stopping ? arena_text(&scratch, "%s  %s", o->name, state_name(o)) : o->name;
        name = ui_shorten(s->font, name, width - 2 * ROW_PAD - 30);
        double w = ceil(ui_width(s->font, name)) + 30;
        if (x > ROW_PAD && x + w > width - ROW_PAD + 4) { x = ROW_PAD - 4; y += TAB; }
        rect r = { x, y, x + w, y + TAB };
        if (o == in->chosen) fill(ctx, (rect){ r.l, r.b - 2, r.r, r.b }, c->dim);
        else if (ui_hot(r)) fill(ctx, r, c->hover);
        icon(ctx, paused ? ICON_PAUSED : ICON_RUNNING, x + 3, y + (TAB - ICON_SIZE) / 2, paused ? c->git_changed : c->git_new);
        text(ctx, s->font, name, x + 21, floor(y + (TAB - shape(s->font, "Ag")->h) / 2), o == in->chosen ? c->fg : c->dim);
        ui_area(r, click(C_SESSION, o, 0), paused && *o->at.reason ? arena_text(&scratch, "Paused: %s", o->at.reason) : state_name(o));
        x += w;
    }
    if (!n) text(ctx, s->font, "Nothing is running", ROW_PAD + 4, floor(y + (TAB - shape(s->font, "Ag")->h) / 2), c->dim);
    fill(ctx, (rect){ 0, y + TAB, width, y + TAB + 1 }, c->guide);
    return y + TAB + 1;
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
        const char *full = *v->value ? arena_text(&scratch, "%s = %s  %s%s%s", v->name, v->value, v->type, v->was ? "\nbefore: " : "", v->was ? v->was : "") : NULL;
        int opened = v->open && v->kids, marked = v->was && !opened; // opened: its parts are below, so only say what it is
        row w = row_next(l, click(C_VAR, v, 0), 0, NULL);
        if (w.seen) {
            row_guides(l, &w, x);
            if (marked) fill(l->ctx, (rect){ 0, w.r.t, EDGE, w.r.b }, c->git_changed);
            if (v->ref) row_icon(l, &w, v->open ? ICON_DOWN : ICON_RIGHT, x, c->dim);
            const char *value = opened ? "" : worth(v->value), *was = marked ? worth(v->was) : "";
            double at = row_text(l, &w, v->name, x + NAME, top == 1 ? c->dim : c->fg) + 8, wide = ui_width(l->s->font, value);
            double before = *was && strcmp(was, value) ? ui_width(l->s->font, was) + ICON_SIZE + 4 : 0;
            if (at + before + wide > w.right) before = 0; // the new one matters more
            // Pointed at, a watched one has buttons there.
            if ((w.hot ? top != 2 : opened) && at + before + wide + 8 + ui_width(l->s->font, v->type) < w.right) { row_end(l, &w, v->type, c->dim); full = opened ? full : NULL; }
            if (before) {
                row_text(l, &w, was, at, c->dim);
                row_icon(l, &w, ICON_GO, at + before - ICON_SIZE - 2, c->dim);
            }
            row_text(l, &w, value, at + before, marked || v->recent ? c->git_changed : c->dim);
            if (full) ui_area(w.r, in->nclicks - 1, full);
        }
        if (v->open) draw_vars(l, v->kids, x + STEP, 0);
    }
}

static void draw_all_vars(list *l) {
    session *s = in->chosen;
    const stop *p = session_shown(s);
    section(l, "Variables", &vars_folded, p->frame < p->nframes ? in_file(p->frames[p->frame].name, row_file(p->frames[p->frame].path)) : NULL, 0, 0, NULL);
    if (vars_folded) return;
    if (!p->nframes && s->state != S_PAUSED) row_note(l, "Pause to see them", l->s->c.dim);
    draw_vars(l, p->vars, BASE, 1);
    section_end(l);
}

static void draw_watches(list *l) {
    palette *c = &l->s->c;
    int typed = run_typing.in == in && run_typing.what == T_WATCH ? run_typing.watch : -1;
    section(l, "Watch", &watch_folded, NULL, ICON_PLUS, click(C_WATCH, NULL, in->nwatches), in->nwatches < MAX_WATCHES ? "Add an Expression" : NULL);
    if (watch_folded || (!in->nwatches && typed < 0)) return;
    var *all = in->chosen ? session_shown(in->chosen)->watched : NULL;
    for (int i = 0; i < in->nwatches; i++) {
        double y = l->y;
        var *v = all;
        while (v && strcmp(v->name, in->watches[i])) v = v->next;
        if (i == typed) draw_field(l, "Expression");
        else if (v) {
            var one = *v;
            one.next = NULL;
            draw_vars(l, &one, BASE, 2); // its click is for v itself:
            for (int k = 0; k < in->nclicks; k++) if (in->clicks[k].p == &one) in->clicks[k].p = v;
        } else {
            row w = row_next(l, click(C_WATCH, NULL, i), 0, NULL);
            row_text(l, &w, in->watches[i], BASE + NAME, c->dim);
        }
        row w = { .r = { 0, y, l->width - 6, y + ROW_H }, .right = l->width - 12, .seen = y >= l->top && y + ROW_H <= l->end };
        if (i == typed || !w.seen || !ui_hot(w.r)) continue;
        fill(l->ctx, (rect){ w.right - 50, w.r.t, w.r.r, w.r.b }, c->hover);
        row_button(l, &w, ICON_CLOSE, click(C_UNWATCH, NULL, i), "Remove");
        row_button(l, &w, ICON_EDIT, click(C_WATCH, NULL, i), "Edit");
    }
    if (typed == in->nwatches) draw_field(l, "Expression");
    section_end(l);
}

static void draw_points(list *l) {
    palette *c = &l->s->c;
    section(l, "Breakpoints", &points_folded, NULL, 0, 0, NULL);
    if (points_folded) return;
    if (!in->p.npoints) row_note(l, "Click next to a line number to add one.", c->dim);
    for (int i = 0; i < in->p.npoints; i++) {
        breakpoint *p = &in->p.points[i];
        int asked = 0, lost = 0; // by all programs?
        for (session *s = sessions; s; s = s->next) if (s->in == in && s->ready) { asked++; lost += session_lost(s, p); }
        lost = p->on && asked && lost == asked;
        if (run_typing.in == in && run_typing.what == T_CONDITION && run_typing.line == p->line && !strcmp(run_typing.path, p->path)) { draw_field(l, "Stop only if, e.g. n == 3"); continue; }
        row w = row_next(l, click(C_POINT, p, 0), 0, lost ? "The debugger found no code here" : p->path);
        if (w.hot) {
            row_button(l, &w, ICON_CLOSE, click(C_POINT_REMOVE, p, 0), "Remove");
            row_button(l, &w, ICON_EDIT, click(C_POINT_EDIT, p, 0), "Condition");
        }
        rect dot = { BASE - 2, w.r.t, BASE + NAME, w.r.b };
        if (w.seen) ui_area(dot, click(C_POINT_ON, p, 0), p->on ? "Turn Off" : "Turn On");
        row_icon(l, &w, p->on && !lost ? ICON_DOT : ICON_RING, BASE, p->on ? c->git_conflict : c->dim);
        double x = row_text(l, &w, arena_text(&scratch, "%s:%d", row_file(p->path), p->line), BASE + NAME, p->on ? c->fg : c->dim);
        row_text(l, &w, p->condition, x + 8, c->dim);
    }
    section_end(l);
}

static double draw_bar(sidebar *s, void *ctx, double width) {
    const session *o = in->chosen;
    const setup *p = &in->p;
    int paused = o && o->state == S_PAUSED, running = o && o->state == S_RUNNING && o->debug;
    int step = paused ? 0 : UI_DISABLED, any = o || run_is_on(in->win);
    const char *first = running ? "Pause (F5)" : "Continue (F5)";
    if (!o && p->ntargets) first = arena_text(&scratch, "%s %s (F5)", *in->last && !in->last_debug ? "Run" : "Debug", *in->last ? in->last : p->targets[0].name);
    struct { int icon; const char *what, *tip; int flags; } all[] = {
        { running ? ICON_PAUSE : ICON_CONTINUE, "continue", first, paused || running || (!o && p->ntargets) ? 0 : UI_DISABLED },
        { ICON_OVER, "next", "Step Over (F10)", step }, { ICON_INTO, "stepIn", "Step Into (F11)", step },
        { ICON_OUT, "stepOut", "Step Out (Shift+F11)", step }, { ICON_RESTART, "restart", "Restart (Ctrl+Shift+F5)", o ? 0 : UI_DISABLED },
        { ICON_STOP, "stop", "Stop (Shift+F5)", any ? 0 : UI_DISABLED },
    };
    double x = ROW_PAD - 4, y = STRIP_H + 7, step_w = fmin(25, floor((width - ROW_PAD) / 6));
    for (int i = 0; i < 6; i++, x += step_w) ui_button(ctx, &s->k, (rect){ x, y, x + 22, y + 22 }, all[i].icon, click(C_DO, all[i].what, 0), all[i].tip, all[i].flags);
    fill(ctx, (rect){ 0, STRIP_H + BAR - 1, width, STRIP_H + BAR }, s->c.guide);
    return STRIP_H + BAR;
}

void run_draw(sidebar *s, void *ctx, double width, double height) {
    in = run_in(s->win);
    in->nclicks = 0;
    ui_begin(&in->ui);
    // Always there, so that starting a program does not move the targets away from the mouse. For the same reason they
    // make room only when it pauses.
    double top = draw_tabs(s, ctx, draw_bar(s, ctx, width), width);
    int debug = in->chosen && in->chosen->debug && (in->chosen->whole || in->chosen->last.nframes);
    list l = rows_begin(s, ctx, &in->at, top, width, height);
    l.y += 6;
    if (!debug) draw_targets(&l);
    if (debug) draw_all_vars(&l);
    if (in->nwatches || debug) draw_watches(&l);
    if (debug) draw_calls(&l);
    draw_points(&l);
    if (debug) draw_targets(&l); // now the least needed
    rows_end(&l, &in->at);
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
    int what = in->clicks[id].what;
    if ((what == C_THREAD || what == C_FRAME || what == C_VAR) && !session_live(in->chosen)) return; // of a stop that is over
    int n = in->clicks[id].n;
    breakpoint *b = p;
    switch (what) {
    case C_FOLD: *(int *)p ^= 1; break;
    case C_EDIT: ipc_send("targets"); break;
    case C_BUILD: case C_RUN: case C_DEBUG:
        if (now() - started < 0.4) break; // a double click
        started = now();
        if (what == C_BUILD) run_build(in, p);
        else run_target(in, p, what == C_DEBUG);
        break;
    case C_DO: run_do(in, p); break;
    case C_SESSION: run_choose(in, p); run_marks(in, 1); break;
    case C_THREAD:
        if (in->chosen->at.thread == n) in->frames_folded ^= 1;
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
