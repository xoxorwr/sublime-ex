// Terminals in Sublime's own tabs. The plugin opens an empty tab under a name we chose;
// whichever sheet has that name gets the terminal, which is drawn in place of its text.
#include "panes.h"
#include "search.h"
#include "term.h"
#include <math.h>

enum { MAX_TABS = 64, WAIT_MS = 3000 };
typedef struct {
    term *t;
    int id, focused;
    void *sheet;    // NULL until its tab is there
    void *win;      // it was opened from
    double since;
    char shown[64]; // name on the tab
} tab;
static tab tabs[MAX_TABS];

static tab *tab_of(void *sheet) {
    for (int i = 0; sheet && i < MAX_TABS; i++) if (tabs[i].t && tabs[i].sheet == sheet) return &tabs[i];
    return NULL;
}

static void tell(const char *what, tab *b, const char *more) {
    char msg[160];
    ipc_send(msg, snprintf(msg, sizeof msg, "%s %d %s", what, b->id, more));
}

// The part of the window a tab is in, if it is in front in its pane.
static char *box_of(tab *b, pane **where) {
    for (int i = 0; i < npanes; i++)
        if (pane_alive(&panes[i])) for (char *c = pane_box(panes[i].ctl); is_control(c); c = sibling(c))
            if (box_sheet(c) == b->sheet) { *where = &panes[i]; return c; }
    return NULL;
}
static void redraw(tab *b) {
    pane *p;
    char *box = b->sheet ? box_of(b, &p) : NULL;
    if (box) repaint_area(p->win, place(box));
}

static void changed(void *arg) {
    tab *b = arg;
    if (term_ended(b->t)) {
        if (b->sheet) tell("end", b, ""); // it tells us when the tab is closed
        else { term_close(b->t); memset(b, 0, sizeof *b); }
        return;
    }
    if (b->sheet && strcmp(b->shown, b->t->name)) {
        strcpy(b->shown, b->t->name);
        tell("title", b, b->shown);
    }
    redraw(b);
}

static int give_up(void *unused) { // no tab came: back into the panel
    (void)unused;
    for (int i = 0; i < MAX_TABS; i++) {
        tab b = tabs[i];
        if (!b.t || b.sheet || now() - b.since < WAIT_MS / 1000.0 - 0.1) continue;
        memset(&tabs[i], 0, sizeof *tabs);
        if (!panel_take(b.win, b.t, 0)) term_close(b.t);
    }
    return 0;
}

int tab_open(void *win, term *t, const char *where) {
    static int ids;
    tab *b = tabs;
    char msg[160];
    while (b < tabs + MAX_TABS && b->t) b++;
    if (b == tabs + MAX_TABS || !ipc_send(msg, snprintf(msg, sizeof msg, "detach %d %s", ids + 1, where))) return 0;
    *b = (tab){ .t = t, .id = ++ids, .win = win, .since = now() };
    t->changed = changed;
    t->panel = b;
    after(WAIT_MS, give_up);
    return 1;
}

static tab *bind(char *box) {
    void *sheet = box_sheet(box);
    tab *b = tab_of(sheet);
    for (int i = 0; sheet && !b && i < MAX_TABS; i++) {
        char name[32];
        snprintf(name, sizeof name, "Terminal %d", tabs[i].id);
        if (!tabs[i].t || tabs[i].sheet || !sheet_has_name(sheet, name)) continue;
        b = &tabs[i];
        b->sheet = sheet;
        mark_layout(box);
        changed(b);
        break;
    }
    return b;
}

static int focused(tab *b, void *win) {
    char *c = host_focus(win);
    return is_sheet_text(c) && box_sheet(text_box(c)) == b->sheet && !panel_has_focus(win) && !search_has_focus();
}

// Only the text control is left visible, over the whole box.
static ctl_layout_fn *orig_layout;
static void box_layout(void *box) {
    orig_layout(box);
    if (!bind(box)) return;
    rect r = *bounds(box), full = { 0, 0, r.r - r.l, r.b - r.t }, none = { 0 };
    for (char *c = child(box); is_control(c); c = sibling(c)) {
        int text = is_sheet_text(child(c));
        set_bounds(c, text ? full : none);
        if (text) set_bounds(child(c), full);
    }
}

static ctl_draw_fn *orig_draw;
static void text_draw(void *ctl, void *ctx) {
    char *box = text_box(ctl);
    tab *b = box ? bind(box) : NULL;
    if (!b || !look.cell_w) { orig_draw(ctl, ctx); return; }
    rect r = *bounds(box);
    int on = focused(b, cur_win);
    if (on != b->focused) term_focus(b->t, b->focused = on);
    for (char *c = child(ctl); is_control(c); c = sibling(c)) set_bounds(c, (rect){ 0 }); // carets
    view_fit(b->t, r.r - r.l, r.b - r.t);
    view_draw(b->t, ctx, (rect){ 0, 0, r.r - r.l, r.b - r.t }, on);
}

static void end(tab *b) {
    if (!b) return;
    term_close(b->t);
    memset(b, 0, sizeof *b);
}
static void gone(void *sheet) { end(tab_of(sheet)); }
void tab_closed(int id) { // Sublime keeps the sheet for a while
    for (int i = 0; i < MAX_TABS; i++) if (tabs[i].t && tabs[i].id == id) end(&tabs[i]);
}

int tab_in_front(void *pane_ctl) {
    char *box = pane_box(pane_ctl);
    return is_control(box) && tab_of(box_sheet(box)) != NULL;
}

void tab_dock(void *win, void *pane_ctl) {
    char *box = pane_box(pane_ctl);
    tab *b = is_control(box) ? tab_of(box_sheet(box)) : NULL, was;
    if (!b) return;
    was = *b;
    if (!panel_take(win, b->t, 1)) return;
    memset(b, 0, sizeof *b);
    tell("dock", &was, "");
}

int tab_event(void *win, event *e) {
    static tab *held;
    int type = event_type(e);
    if (type == EV_KEY || type == EV_TEXT) {
        char *c = host_focus(win);
        tab *b = is_sheet_text(c) ? tab_of(box_sheet(text_box(c))) : NULL;
        if (!b || !focused(b, win)) return -1;
        key_event k = event_key(e);
        if (type == EV_KEY && (k.mods & (M_CTRL | M_SHIFT | M_ALT)) == M_CTRL && (k.key == K_PAGE_UP || k.key == K_PAGE_DOWN)) return -1;
        int res = view_key(b->t, e);
        redraw(b);
        return res;
    }
    if (type != EV_BUTTON && type != EV_MOTION && type != EV_WHEEL) return -1;
    mouse_event m = event_mouse(e);
    pane *p = NULL;
    tab *b = held;
    char *box = NULL;
    if (b && b->t) box = box_of(b, &p);
    else {
        held = NULL;
        p = pane_at(win, m.x, m.y);
        for (box = p ? pane_box(p->ctl) : NULL; is_control(box); box = sibling(box)) {
            rect r = place(box);
            if (m.x >= r.l && m.x < r.r && m.y >= r.t && m.y < r.b) break;
        }
        b = is_control(box) ? tab_of(box_sheet(box)) : NULL;
        if (b && covered(box, m.x, m.y)) b = NULL;
    }
    if (!b || !box) return -1;
    if (type == EV_BUTTON) {
        if (!m.pressed && !held) return -1;
        held = m.pressed ? b : NULL;
        if (m.button == B_LEFT) event_pass(win, e); // moves the focus
        box = box_of(b, &p);
        if (!box) return 1;
    }
    if (view_mouse(b->t, e, place(box), m.x, m.y)) redraw(b);
    return type == EV_MOTION && !held ? -1 : 1;
}

int tab_install(void) { return host_hook_sheets(box_layout, &orig_layout, text_draw, &orig_draw, gone); }
