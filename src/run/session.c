#include "run.h"
#include "os.h"
#include "problems.h"
#include "str.h"

enum { MAX_FRAMES = 100, MAX_PARTS = 200, SETTLE_MS = 150, SLOW_MS = 350, OLD_MS = 500 };

static void say(session *s, const char *text) { if (s->term) term_print(s->term, text); }
static void complain(session *s, const char *what, const char *why) {
    say(s, arena_text(&scratch, "\r\n\x1b[31m%s: %s\x1b[0m\r\n", what, why));
}

static void set_state(session *s, int state) {
    s->state = state;
    s->since = now();
    if (s->term) {
        s->term->icon = state == S_ENDED ? 0 : state == S_PAUSED ? ICON_PAUSED : ICON_RUNNING;
        s->term->icon_color = state == S_PAUSED ? (scheme_yellow ? scheme_yellow : 0xff8dc0e2) : (scheme_green ? scheme_green : 0xff48a040);
        if (s->term->changed) s->term->changed(s->term->panel);
    }
    run_changed();
}

static void forget_stops(session *s) {
    arena_free(&s->at.mem);
    arena_free(&s->last.mem);
    s->at = s->last = (stop){ .reason = "" };
    s->vars = s->watched = s->hovered = NULL;
    s->asked = NULL;
    s->nasked = s->pending = s->whole = s->step = 0;
    s->stops++;
}

// What the panel shows. Replies come one by one, so a new stop takes the place of the last one when it is complete.
const stop *session_shown(const session *s) {
    static const stop none = { .reason = "" };
    return s->hidden ? &none : s->whole ? &s->at : &s->last;
}
int session_live(const session *s) { return s->state == S_PAUSED && s->whole; }

static void show_stop(session *s) {
    s->at.vars = s->vars;
    s->at.watched = s->watched;
    s->whole = 1;
    s->hidden = 0;
}
static void landed(session *s) { if (!--s->pending) show_stop(s); } // after what the reply made us ask

static int refresh(void *unused) {
    (void)unused;
    for (session *s = sessions; s; s = s->next) {
        double ms = (now() - s->since) * 1000;
        if (s->state == S_PAUSED && !s->whole && ms >= SLOW_MS) show_stop(s); // some of it is better than the last one
        else if (s->state == S_RUNNING && !s->hidden && ms >= OLD_MS) s->hidden = 1;
        else continue;
        run_changed();
    }
    return 0;
}

// It is over once its program has ended and its debugger is gone.
static void check_over(session *s) {
    if (s->dap || s->state == S_ENDED || (s->term && !s->term->told)) return;
    forget_stops(s);
    arena_free(&s->lost.mem);
    s->lost = (hashes){ 0 };
    s->placed = NULL;
    s->nplaced = 0;
    char *how = s->stopping > 0 ? "stopped" : s->only_build && !s->building ? "built" : arena_text(&scratch, "%s %d", s->building ? "build failed:" : "ended with", s->status);
    say(s, arena_text(&scratch, "\r\n\x1b[2m[%s]\x1b[0m\r\n", how));
    set_state(s, S_ENDED);
    int again = s->again;
    s->again = s->give_up = 0;
    if (again) session_start(s);
    else run_over(s);
}

static int give_up(void *unused) {
    (void)unused;
    for (session *s = sessions, *next; s; s = next) {
        next = s->next;
        if (!s->dap || !s->give_up || now() < s->give_up) continue;
        dap_drop(s->dap);
        s->dap = NULL;
        if (s->term) term_stop(s->term);
        check_over(s);
    }
    return 0;
}
static void end_soon(session *s) { // its debugger was asked to go, or should by itself
    s->give_up = now() + 2;
    after(2050, give_up);
}

// Breakpoints

static uint64_t point_hash(const breakpoint *p) { return hash_text(p->line, p->path); }
int session_lost(session *s, const breakpoint *p) { return hashes_have(&s->lost, point_hash(p)); }

static void on_breakpoints(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    (void)problem;
    int n = 0;
    if (tag >= s->in->p.npoints) return;
    const char *path = s->in->p.points[tag].path; // the first one of its file
    const json *b = json_get(body, "breakpoints");
    b = b ? b->first : NULL;
    for (int i = tag; b && i < s->in->p.npoints; i++) {
        breakpoint *p = &s->in->p.points[i];
        if (strcmp(p->path, path) || !p->on) continue;
        hashes_put(&s->lost, point_hash(p), !json_number(b, "verified", 1));
        arena_add(&s->lost.mem, s->placed, s->nplaced) = (placed){ json_number(b, "id", -1), point_hash(p) };
        b = b->next;
        n++;
    }
    if (n) run_changed();
}

// gdb finds the place of some only once the program is loaded.
static void on_breakpoint(session *s, const json *b) {
    double id = json_number(b, "id", -2);
    for (int i = 0; i < s->nplaced; i++) if (s->placed[i].id == id) hashes_put(&s->lost, s->placed[i].point, !json_number(b, "verified", 1));
    run_changed();
}

static void send_file(session *s, const char *path, int first) {
    char *list = "";
    for (int i = 0; i < s->in->p.npoints; i++) {
        breakpoint *p = &s->in->p.points[i];
        if (strcmp(p->path, path) || !p->on) continue;
        list = arena_text(&scratch, "%s%s{\"line\":%d%s%s}", list, *list ? "," : "", p->line, *p->condition ? ",\"condition\":" : "",
                          *p->condition ? json_quote(&scratch, p->condition) : "");
    }
    dap_ask(s->dap, on_breakpoints, first, "setBreakpoints", "\"source\":{\"path\":%s},\"breakpoints\":[%s]", json_quote(&scratch, path), list);
}

void session_breakpoints(session *s, const char *path) {
    if (!s->dap || !s->ready) return;
    if (path) {
        int first = 0;
        while (first < s->in->p.npoints && strcmp(s->in->p.points[first].path, path)) first++;
        send_file(s, path, first);
        return;
    }
    for (int i = 0; i < s->in->p.npoints; i++) {
        int seen = 0;
        for (int j = 0; j < i && !seen; j++) seen = !strcmp(s->in->p.points[j].path, s->in->p.points[i].path);
        if (!seen) send_file(s, s->in->p.points[i].path, i);
    }
}

// Where it is paused

static const char *keep(session *s, const char *text) { return arena_copy(&s->at.mem, text, strlen(text)); }

static void ask_parts(session *s, var *v);

static const var *find(const var *v, uint64_t path) {
    for (const var *in; v; v = v->next) {
        if (v->path == path) return v;
        if ((in = find(v->kids, path))) return in;
    }
    return NULL;
}

// Only what one step did in one call is a change: in another call, the same name is another variable.
static void compare(session *s, var *v, const var *all) {
    if (!s->same_call || s->at.frame != s->last.frame || v->twice) return;
    const var *o = find(all, v->path);
    if (!o || o->twice) return;
    if (strcmp(o->value, v->value)) v->was = keep(s, o->value);
    else v->recent = o->was != NULL;
}

static void take_parts(session *s, var **at, uint64_t path, const json *list) {
    var *first = NULL;
    int n = 0;
    for (const json *j = list ? list->first : NULL; j && n < MAX_PARTS; j = j->next, n++) {
        var *v = *at = arena_get(&s->at.mem, sizeof *v);
        at = &v->next;
        if (!first) first = v;
        v->name = keep(s, json_text(j, "name"));
        v->value = keep(s, json_text(j, "value"));
        v->type = keep(s, json_text(j, "type"));
        v->ref = json_number(j, "variablesReference", 0);
        v->path = hash_text(path, v->name);
        for (var *o = first; o != v; o = o->next) if (o->path == v->path) o->twice = v->twice = 1;
    }
    for (var *v = first; v; v = v->next) {
        compare(s, v, s->last.vars);
        if (v->ref && hashes_have(&s->opened, v->path)) { v->open = 1; ask_parts(s, v); }
    }
}

// Replies carry the number of the stop in the high half of their tag, so that late ones are dropped.
static int tagged(session *s, int n) { return (s->stops & 0x7ff) << 20 | (n & 0xfffff); }
static int late(session *s, int tag) { return tag >> 20 != (s->stops & 0x7ff); }

static void on_parts(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    if (late(s, tag)) return;
    var *v = s->asked[tag & 0xfffff];
    if (problem) v->value = keep(s, problem);
    take_parts(s, &v->kids, v->path, json_get(body, "variables"));
    landed(s);
    run_changed();
}
static void ask_parts(session *s, var *v) {
    if (v->asked || s->nasked > 0xfffff) return;
    v->asked = 1;
    s->pending++;
    arena_add(&s->at.mem, s->asked, s->nasked) = v;
    dap_ask(s->dap, on_parts, tagged(s, s->nasked - 1), "variables", "\"variablesReference\":%.0f", v->ref);
}

static void on_scopes(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    (void)problem;
    if (late(s, tag)) return;
    if ((tag & 0xfffff) != s->at.frame) { landed(s); return; }
    s->vars = NULL;
    var **at = &s->vars;
    const json *list = json_get(body, "scopes");
    uint64_t in = hash_text(0, s->at.frame < s->at.nframes ? s->at.frames[s->at.frame].name : "");
    for (const json *j = list ? list->first : NULL; j; j = j->next) {
        var *v = *at = arena_get(&s->at.mem, sizeof *v);
        const char *hint = json_text(j, "presentationHint");
        at = &v->next;
        v->name = keep(s, json_text(j, "name"));
        v->value = v->type = "";
        v->ref = json_number(j, "variablesReference", 0);
        v->path = hash_text(in, v->name);
        // The first is open unless closed by hand; others hold a lot, such as registers.
        int wanted = j == list->first || !strcmp(hint, "locals") || !strcmp(hint, "arguments");
        uint64_t mine = hash_text(1, v->name);
        if (v->ref && wanted != hashes_have(&s->opened, mine)) { v->open = 1; ask_parts(s, v); }
        v->plain = wanted && v->open;
    }
    landed(s);
    run_changed();
}

static void on_watched(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    if (late(s, tag)) return;
    var *v = s->asked[tag & 0xfffff];
    v->value = keep(s, problem ? "not available" : json_text(body, "result"));
    v->type = keep(s, json_text(body, "type"));
    v->ref = json_number(body, "variablesReference", 0);
    if (problem) v->twice = 1; // nothing to compare with, next time either
    compare(s, v, s->last.watched);
    if (v->ref && hashes_have(&s->opened, v->path)) { v->open = 1; ask_parts(s, v); }
    landed(s);
    run_changed();
}

void session_watch(session *s) {
    if (!s->dap || s->state != S_PAUSED || s->at.frame >= s->at.nframes) return;
    var **at = &s->watched;
    *at = NULL;
    for (int i = 0; i < s->in->nwatches; i++) {
        var *v = *at = arena_get(&s->at.mem, sizeof *v);
        at = &v->next;
        v->name = keep(s, s->in->watches[i]);
        v->value = v->type = "";
        v->path = hash_text(2, v->name);
        arena_add(&s->at.mem, s->asked, s->nasked) = v;
        s->pending++;
        dap_ask(s->dap, on_watched, tagged(s, s->nasked - 1), "evaluate", "\"expression\":%s,\"frameId\":%d,\"context\":\"watch\"",
                json_quote(&scratch, v->name), s->at.frames[s->at.frame].id);
    }
    if (!s->pending) show_stop(s); // none is left
}

static const char *cut(const char *text, int most) { return json_quote(&scratch, arena_copy(&scratch, text, strnlen(text, most))); }
static void tell_hovered(session *s, const var *v) {
    char *parts = "";
    int n = 0;
    for (const var *k = v->kids; k && n < 13; k = k->next, n++) // the message has a limit
        parts = arena_text(&scratch, "%s%s[%s,%s,%d]", parts, n ? "," : "", cut(k->name, 60), cut(k->value, 200), k->was != NULL);
    ipc_send("hover %d {\"value\":%s,\"type\":%s,\"changed\":%d,\"parts\":[%s]}", s->hover_view, cut(v->value, 1000), cut(v->type, 200), v->was != NULL, parts);
}
static void on_hovered_parts(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    if (late(s, tag)) return;
    var *v = s->asked[tag & 0xfffff];
    if (v != s->hovered) return; // the mouse went on
    if (!problem) take_parts(s, &v->kids, v->path, json_get(body, "variables"));
    tell_hovered(s, v);
}
static void on_hover(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    if (late(s, tag)) return;
    var *v = s->asked[tag & 0xfffff];
    if (v != s->hovered || problem) return;
    v->value = keep(s, json_text(body, "result"));
    v->type = keep(s, json_text(body, "type"));
    v->ref = json_number(body, "variablesReference", 0);
    compare(s, v, s->last.vars);
    if (v->ref) dap_ask(s->dap, on_hovered_parts, tag, "variables", "\"variablesReference\":%.0f", v->ref);
    else if (*v->value) tell_hovered(s, v);
}
void session_hover(session *s, const char *what, int view) {
    if (!s->dap || s->state != S_PAUSED || s->at.frame >= s->at.nframes || s->nasked > 0xfffff) return;
    var *v = s->hovered = arena_get(&s->at.mem, sizeof *v);
    v->name = keep(s, what);
    v->path = hash_text(3, what);
    for (var *scope = s->at.vars, *k = NULL; scope && !k; scope = scope->next) { // the one that the tab shows, whose last value is known
        for (k = scope->kids; k && strcmp(k->name, what); k = k->next);
        if (k) v->path = k->path;
    }
    s->hover_view = view;
    arena_add(&s->at.mem, s->asked, s->nasked) = v;
    dap_ask(s->dap, on_hover, tagged(s, s->nasked - 1), "evaluate", "\"expression\":%s,\"frameId\":%d,\"context\":\"hover\"", json_quote(&scratch, what), s->at.frames[s->at.frame].id);
}

void session_frame(session *s, int i) {
    if (!s->dap || s->state != S_PAUSED || i >= s->at.nframes) return;
    s->at.frame = i;
    s->vars = NULL;
    s->pending++;
    dap_ask(s->dap, on_scopes, tagged(s, i), "scopes", "\"frameId\":%d", s->at.frames[i].id);
    session_watch(s);
    run_changed();
    run_marks(s->in, 0);
}

// Are the callers of a's i-th function those of b's j-th, each still at the same line?
static int same_callers(const stop *a, int i, const stop *b, int j) {
    if (a->thread != b->thread || a->nframes - i != b->nframes - j || i >= a->nframes || a->nframes >= MAX_FRAMES || b->nframes >= MAX_FRAMES) return 0;
    for (i++, j++; i < a->nframes; i++, j++)
        if (a->frames[i].line != b->frames[j].line || strcmp(a->frames[i].name, b->frames[j].name)) return 0;
    return 1;
}
static void follow(session *s) { // what the step did: stay in the call, or leave it
    const stop *at = &s->at, *last = &s->last;
    s->same_call = s->compare && same_callers(at, 0, last, 0) && !strcmp(at->frames[0].name, last->frames[0].name);
    int left = s->compare && same_callers(at, 0, last, 1) && !strcmp(at->frames[0].name, last->frames[1].name);
    s->at.returned = left ? keep(s, last->frames[0].name) : NULL;
}

static void on_frames(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    if (late(s, tag)) return;
    const json *list = json_get(body, "stackFrames");
    int n = 0, first = -1;
    s->at.frames = NULL;
    for (const json *j = list ? list->first : NULL; j; j = j->next) {
        const char *path = json_text(json_get(j, "source"), "path");
        if (*path && !path_is_file(path)) path = "";
        if (*path && first < 0) first = n; // where our code is
        arena_add(&s->at.mem, s->at.frames, n) = (frame){ json_number(j, "id", 0), json_number(j, "line", 0), keep(s, dlang_name(&scratch, json_text(j, "name"))), keep(s, path) };
    }
    s->at.nframes = n;
    follow(s);
    if (problem) complain(s, "Call stack", problem);
    session_frame(s, first < 0 ? 0 : first);
    landed(s);
    run_changed();
    run_paused(s);
}

void session_thread(session *s, int id) {
    if (!s->dap || s->state != S_PAUSED) return;
    s->thread = s->at.thread = id;
    s->pending++;
    dap_ask(s->dap, on_frames, tagged(s, 0), "stackTrace", "\"threadId\":%d,\"startFrame\":0,\"levels\":%d", id, MAX_FRAMES);
}

static void on_threads(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    (void)problem;
    const json *list = json_get(body, "threads");
    if (s->state != S_PAUSED) { if (!s->thread && list && list->first) s->thread = json_number(list->first, "id", 0); return; }
    if (late(s, tag)) return;
    s->at.threads = NULL;
    s->at.nthreads = 0;
    for (const json *j = list ? list->first : NULL; j; j = j->next)
        arena_add(&s->at.mem, s->at.threads, s->at.nthreads) = (thread){ json_number(j, "id", 0), keep(s, json_text(j, "name")) };
    if (!s->thread && s->at.nthreads) session_thread(s, s->at.threads[0].id);
    landed(s);
    run_changed();
}

void session_open(session *s, var *v) {
    int scope = 0;
    for (var *top = s->at.vars; top; top = top->next) scope |= top == v;
    if (!v->ref || !s->dap || !session_live(s)) return;
    v->open ^= 1;
    uint64_t h = scope ? hash_text(1, v->name) : v->path;
    hashes_put(&s->opened, h, !hashes_have(&s->opened, h));
    if (v->open) ask_parts(s, v);
    run_changed();
}

static void paused(session *s, const json *body) {
    s->compare = s->step && s->whole;
    if (s->whole) {
        arena_free(&s->last.mem);
        s->last = s->at;
    } else arena_free(&s->at.mem); // never shown
    s->at = (stop){ 0 };
    s->vars = s->watched = s->hovered = NULL;
    s->asked = NULL;
    s->nasked = s->whole = s->same_call = s->stepping = s->step = 0;
    s->stops++;
    s->at.reason = keep(s, *json_text(body, "description") ? json_text(body, "description") : json_text(body, "reason"));
    s->thread = json_number(body, "threadId", 0);
    set_state(s, S_PAUSED);
    s->pending = 1;
    dap_ask(s->dap, on_threads, tagged(s, 0), "threads", "%s", "");
    if (s->thread) session_thread(s, s->thread);
    after(SLOW_MS + 20, refresh);
}

static void resumed(session *s) {
    if (s->state != S_PAUSED) return;
    s->stepping = 0;
    set_state(s, S_RUNNING);
    run_marks(s->in, 0);
    after(OLD_MS + 20, refresh);
}
static int settle(void *unused) { // steps that are not back yet are really running
    (void)unused;
    for (session *s = sessions; s; s = s->next) if (s->stepping && now() >= s->went + SETTLE_MS / 1000.0) resumed(s);
    return 0;
}

static void on_go(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    (void)body;
    if (!problem || late(s, tag)) return;
    s->stepping = 0;
    complain(s, "Debugger", problem);
}

void session_go(session *s, const char *how) {
    int pause = !strcmp(how, "pause");
    if (!s->dap || s->stepping || (s->state != S_PAUSED && !(pause && s->state == S_RUNNING))) return;
    if (pause && s->state == S_PAUSED) return;
    dap_ask(s->dap, on_go, tagged(s, 0), how, "\"threadId\":%d", s->thread ? s->thread : 1);
    if (pause) return;
    s->stepping = 1;
    s->step = strcmp(how, "continue") != 0;
    s->went = now();
    after(SETTLE_MS + 10, settle);
}

// Its debugger

static void on_launched(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    (void)body; (void)tag;
    if (!problem) {
        if (s->state == S_STARTING) set_state(s, S_RUNNING);
        dap_ask(s->dap, on_threads, tagged(s, 0), "threads", "%s", ""); // to be able to pause
        return;
    }
    complain(s, "Could not start", problem);
    s->status = 1;
    session_stop(s);
}

static void on_initialized(void *owner, const json *body, const char *problem, int tag) {
    session *s = owner;
    (void)body; (void)tag;
    if (problem) { complain(s, "Debugger", problem); session_stop(s); return; }
    dap_ask(s->dap, on_launched, 0, "launch", "%s", s->t.launch);
}

static void on_event(void *owner, const char *name, const json *body) {
    session *s = owner;
    if (!strcmp(name, "initialized")) {
        s->ready = 1;
        session_breakpoints(s, NULL);
        dap_ask(s->dap, NULL, 0, "configurationDone", "%s", "");
    } else if (!strcmp(name, "stopped")) paused(s, body);
    else if (!strcmp(name, "continued")) { if (!s->stepping) resumed(s); }
    else if (!strcmp(name, "breakpoint")) on_breakpoint(s, json_get(body, "breakpoint"));
    else if (!strcmp(name, "exited")) s->status = json_number(body, "exitCode", 0);
    else if (!strcmp(name, "terminated")) {
        if (json_get(body, "restart")) return;
        dap_ask(s->dap, NULL, 0, "disconnect", "%s", "");
        if (!s->stopping) s->stopping = -1; // it ended by itself: only make sure that the debugger does too
        s->ready = 0;
        end_soon(s);
    } else if (!strcmp(name, "output")) {
        const char *what = json_text(body, "category");
        if (strcmp(what, "stdout") && strcmp(what, "stderr")) return; // the debugger's own
        const char *text = json_text(body, "output");
        char *out = arena_get(&scratch, strlen(text) * 2 + 1), *o = out;
        for (; *text; text++) { if (*text == '\n') *o++ = '\r'; *o++ = *text; }
        say(s, out);
    }
}

static void on_asked(void *owner, const char *what, const json *a, int id) {
    session *s = owner;
    if (strcmp(what, "runInTerminal") || !s->term) { dap_answer(s->dap, what, id, NULL); return; }
    char **argv = NULL, **env = NULL;
    int n = 0, k = 0;
    const json *list = json_get(a, "args"), *vars = json_get(a, "env");
    for (const json *j = list ? list->first : NULL; j; j = j->next) arena_add(&scratch, argv, n) = (char *)(j->text ? j->text : "");
    arena_add(&scratch, argv, n) = NULL;
    for (const json *j = vars && vars->type == J_OBJECT ? vars->first : NULL; j; j = j->next)
        if (j->text) arena_add(&scratch, env, k) = arena_text(&scratch, "%s=%s", j->key, j->text);
    arena_add(&scratch, env, k) = NULL;
    const char *dir = json_text(a, "cwd");
    s->term->keep = 1; // what the build said
    if (n > 1 && term_run(s->term, argv, env, *dir ? dir : s->t.dir))
        dap_answer(s->dap, what, id, arena_text(&scratch, "{\"processId\":%d}", pty_pid(s->term->shell)));
    else dap_answer(s->dap, what, id, NULL);
}

static void on_debugger_gone(void *owner) {
    session *s = owner;
    s->dap = NULL;
    s->ready = 0;
    if (s->term && !s->term->told) term_stop(s->term); // no program without its debugger
    else if (!s->stopping) complain(s, "Debugger", "it ended unexpectedly");
    check_over(s);
}

// Then its lines are not those of the source. With a build, that is up to it.
static void warn_old(session *s) {
    double built = file_time(s->t.program);
    if (*s->t.build || !built) return;
    for (int i = 0; i < s->in->p.npoints; i++) {
        const char *path = s->in->p.points[i].path, *file = strrchr(path, '/'), *program = strrchr(s->t.program, '/');
        if (!s->in->p.points[i].on || file_time(path) <= built) continue;
        say(s, arena_text(&scratch, "\x1b[33m%s has changed since %s was built, so breakpoints can be off.\r\n"
                          "Build it again, or add a \"build\" command to this target.\x1b[0m\r\n",
                          file ? file + 1 : path, program ? program + 1 : s->t.program));
        s->term->keep = 1;
        return;
    }
}

static void debug(session *s) {
    if (*s->t.problem) { complain(s, "Cannot debug", s->t.problem); s->status = 1; check_over(s); return; }
    warn_old(s);
    set_state(s, S_STARTING);
    s->dap = dap_start(s->t.debugger, s->t.dir, (dap_calls){ on_event, on_asked, on_debugger_gone }, s);
    if (!s->dap) {
        complain(s, s->t.debugger[0], "could not start this debugger. Is it installed?");
        s->status = 1;
        check_over(s);
        return;
    }
    dap_ask(s->dap, on_initialized, 0, "initialize", "\"clientID\":\"sublime-ex\",\"adapterID\":\"debug\",\"linesStartAt1\":true,\"columnsStartAt1\":true,"
            "\"pathFormat\":\"path\",\"supportsRunInTerminalRequest\":true,\"supportsVariableType\":true");
}

// Its program

static int shell_run(session *s, const char *command, const char *dir) {
    char *argv[] = { "/bin/sh", "-c", (char *)command, NULL };
    if (term_run(s->term, argv, NULL, dir)) return 1;
    complain(s, command, "could not start");
    s->status = 1;
    return 0;
}

static void go(session *s) { // built, or nothing to build
    s->building = 0;
    if (s->only_build) { check_over(s); return; }
    if (s->debug) { debug(s); return; }
    set_state(s, S_RUNNING);
    if (!shell_run(s, s->t.cmd, s->t.dir)) check_over(s);
}

static void on_program(void *owner, int gone) {
    session *s = owner;
    if (gone) {
        s->term = NULL;
        if (s->dap) dap_drop(s->dap);
        run_gone(s);
        return;
    }
    problems_built(s->term);
    if (s->building || !s->debug) s->status = pty_status(s->term->shell);
    if (s->building && !s->status && !s->stopping) { go(s); return; }
    if (s->dap && !s->stopping) { // the debugger tells what it returned, so give it a moment
        s->stopping = -1;
        end_soon(s);
        return;
    }
    check_over(s);
}

session *session_new(const char *name, workspace *w) {
    arena mem = { 0 };
    session *s = arena_get(&mem, sizeof *s);
    s->mem = mem;
    s->in = w;
    s->at.reason = s->last.reason = "";
    snprintf(s->name, sizeof s->name, "%s", name);
    s->term = term_for(s->name, on_program, s);
    if (panel_show(w->win, s->term)) return s;
    term_close(s->term); // which frees it too
    return NULL;
}

void session_aim(session *s, const target *t, int how) {
    arena *a = &s->target_mem;
    char **argv = NULL;
    int n = 0;
    arena_empty(a);
#define COPY(x) arena_copy(a, t->x, strlen(t->x))
    s->t = (target){ .name = COPY(name), .build = COPY(build), .build_dir = COPY(build_dir), .cmd = COPY(cmd), .dir = COPY(dir), .launch = COPY(launch), .program = COPY(program), .problem = COPY(problem) };
#undef COPY
    for (char **from = t->debugger; from && *from; from++) arena_add(a, argv, n) = arena_copy(a, *from, strlen(*from));
    arena_add(a, argv, n) = NULL;
    s->t.debugger = argv;
    s->debug = how == HOW_DEBUG;
    s->only_build = how == HOW_BUILD;
}

static void begin(session *s) {
    s->waiting = 0;
    s->stopping = s->status = s->thread = 0;
    if ((s->building = *s->t.build != 0)) {
        say(s, arena_text(&scratch, "\x1b[2m$ %s\x1b[0m\r\n", s->t.build));
        set_state(s, S_BUILDING);
        problems_build(s->term, s->in->win, s->t.build, s->t.build_dir);
        if (!shell_run(s, s->t.build, s->t.build_dir)) { problems_built(s->term); check_over(s); }
        return;
    }
    go(s);
}

void session_saved(workspace *w) {
    for (session *s = sessions, *next; s; s = next) { next = s->next; if (s->in == w && s->waiting) begin(s); }
}
static int go_anyway(void *unused) {
    (void)unused;
    for (workspace *w = workspaces; w; w = w->next) session_saved(w);
    return 0;
}

void session_start(session *s) {
    if (!s->in->id || !ipc_send("saving %d", s->in->id)) { begin(s); return; }
    s->waiting = 1;
    set_state(s, S_STARTING);
    after(3000, go_anyway); // if the plugin has a problem
}

// Asks its debugger to end it; asked twice, ends both.
void session_stop(session *s) {
    if (s->state == S_ENDED) return;
    int asked = s->stopping > 0;
    s->stopping = 1;
    s->waiting = 0;
    if (s->dap && !asked) {
        dap_ask(s->dap, NULL, 0, "disconnect", "\"terminateDebuggee\":true");
        end_soon(s);
    } else if (s->dap) { dap_drop(s->dap); s->dap = NULL; }
    if (s->term && !s->dap) term_stop(s->term);
    check_over(s);
}

void session_restart(session *s) {
    if (s->state == S_ENDED) { session_start(s); return; }
    s->again = 1;
    session_stop(s);
}
