// What is typed in the panel: a watched expression, or the condition of a breakpoint.
#include "run.h"
#include "os.h"
#include "search.h"

typing run_typing;

static void changed(field *f) { (void)f; sidebar_repaint_all(); }

void run_type(workspace *w, int what, int watch, const breakpoint *p) {
    panel_blur(w->win);
    run_typing = (typing){ .in = w, .what = what, .watch = watch };
    if (p) snprintf(run_typing.path, sizeof run_typing.path, "%s", p->path);
    if (p) run_typing.line = p->line;
    field_set(&run_typing.f, p ? p->condition : watch < w->nwatches ? w->watches[watch] : "");
    field_select_all(&run_typing.f);
}

int run_blur(void) {
    int had = run_typing.what != T_NOTHING;
    run_typing.what = T_NOTHING;
    return had;
}

void run_unwatch(workspace *w, int i) {
    memmove(w->watches[i], w->watches[i + 1], (--w->nwatches - i) * sizeof *w->watches);
    for (session *s = sessions; s; s = s->next) if (s->in == w) session_watch(s);
}

static void enter(void) {
    typing *t = &run_typing;
    workspace *w = t->in;
    const char *s = t->f.s + strspn(t->f.s, " ");
    if (t->what == T_CONDITION) ipc_send("point condition %d %s\n%s", t->line, t->path, s);
    else if (*s) {
        snprintf(w->watches[t->watch], sizeof *w->watches, "%s", s);
        if (t->watch == w->nwatches) w->nwatches++;
        for (session *o = sessions; o; o = o->next) if (o->in == w) session_watch(o);
    } else if (t->watch < w->nwatches) run_unwatch(w, t->watch);
    run_blur();
}

int run_key(event *e) {
    if (run_typing.what == T_NOTHING) return -1;
    key_event k = event_key(e);
    if (event_type(e) == EV_KEY && k.pressed && !(k.mods & (M_CTRL | M_ALT))) switch (k.key) {
    case K_ENTER: case K_PAD_ENTER: enter(); return 1;
    case K_ESCAPE: run_blur(); return 1;
    case K_TAB: case 9: return 1;
    }
    return field_key(&run_typing.f, e, changed);
}
