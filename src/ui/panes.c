#include "panes.h"

pane panes[MAX_PANES];
int npanes;

static int overlaps(rect a, rect b) {
    return a.l < b.r - 1 && b.l < a.r - 1 && a.t < b.b - 1 && b.t < a.b - 1;
}

// Panes tile the window, so a new position evicts any stale pane it overlaps.
static void track_pane(pane p) {
    int n = 0;
    for (int i = 0; i < npanes; i++) {
        pane q = panes[i];
        if (q.win == p.win && q.ctl == p.ctl && !memcmp(&q.r, &p.r, sizeof(rect))) return;
        if (q.ctl != p.ctl && !(q.win == p.win && overlaps(q.r, p.r))) panes[n++] = q;
    }
    npanes = n;
    if (npanes == MAX_PANES) return;
    panes[npanes++] = p;
    if (getenv("STMOD_TEST"))
        fprintf(stderr, "[stmod] pane %p at %g,%g,%g,%g tabs=%g (%d known)\n",
                p.ctl, p.r.l, p.r.t, p.r.r, p.r.b, p.tabs_h, npanes);
}

static ctl_draw_fn *orig_pane_draw;
static void pane_draw(void *ctl, void *ctx, void *rects, int n, rect area) {
    double t[4];
    if (cur_win && ctx_transform(ctx, t) && t[2] > 0 && t[3] > 0) {
        rect b = *bounds(ctl);
        char *tabs = pane_tabs(ctl);
        double x = t[0] / t[2], y = t[1] / t[3];
        rect tb = tabs ? *bounds(tabs) : (rect){ 0 };
        track_pane((pane){ cur_win, ctl, parent(ctl), { x, y, x + b.r - b.l, y + b.b - b.t }, tb.b - tb.t });
    }
    orig_pane_draw(ctl, ctx, rects, n, area);
}

int pane_alive(const pane *p) {
    for (char *c = child(p->grid); is_control(c); c = sibling(c)) if (c == p->ctl) return 1;
    return 0;
}

void panes_forget(void *win) {
    int n = 0;
    for (int i = 0; i < npanes; i++) if (panes[i].win != win) panes[n++] = panes[i];
    npanes = n;
}

pane *pane_at(void *win, double x, double y) {
    for (int i = 0; i < npanes; i++) {
        if (panes[i].win == win && inside(panes[i].r, x, y) && pane_alive(&panes[i])) return &panes[i];
    }
    return NULL;
}

char *sheet_box(void *sheet, pane **where) {
    for (int i = 0; i < npanes; i++)
        if (pane_alive(&panes[i])) for (char *c = pane_box(panes[i].ctl); is_control(c); c = sibling(c))
            if (box_sheet(c) == sheet) { *where = &panes[i]; return c; }
    return NULL;
}

int panes_install(void) {
    return host_hook_panes(pane_draw, &orig_pane_draw);
}
