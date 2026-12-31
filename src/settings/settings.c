#include "settings.h"
#include "field.h"
#include "json.h"
#include "keys.h"
#include "os.h"
#include "search.h"
#include "rows.h"
#include "str.h"
#include <ctype.h>
#include <math.h>

enum { NOTES = 5, EDGE = 3 };
enum { IN_SEARCH = 1, IN_LIST, IN_VALUE }; // focus
enum { A_SEARCH = 1, A_CHANGED, A_VALUE, A_GROUP = 1000, A_SECTION = 2000, A_FILE = 9000, A_ITEM = 10000 };
enum { ON_ROW, ON_CONTROL, ON_RESET, ON_NOTE, ACTIONS = ON_NOTE + NOTES }; // of an item
typedef struct {
    const char *file, *key, *value, *was; // was: the default, NULL if it is not changed
    char kind; // b: on or off, n: number, s: text, c: one of some, o: anything else, u: nothing declares it
    const char **about; int nabout;
    const char *tip; // the same as one text
    struct { const char *text, *file; } notes[NOTES]; int nnotes; // other files with a value
    int shown; // by the search
} item;
typedef struct { const char *name; int first, n, open; } section; // items
typedef struct { const char *name; int first, n, open; } group;   // sections

static arena mem; // of all below; new each time the plugin sends them
static item *items; static int nitems;
static section *sections; static int nsections;
static group *groups; static int ngroups;
static int *order, norder; // the items that are drawn
static struct { char file[256], key[256]; } chosen; // its explanation is shown
static field query, value;
static int focus, only_changed, reveal, loaded;
static scroller at;
ui_state settings_ui = { .hot = -1, .mx = -1, .my = -1, .repaint = sidebar_repaint_all };

static int is_changed(const item *t) { return t->was || t->kind == 'u'; }
static int is_chosen(const item *t) { return !strcmp(t->key, chosen.key) && !strcmp(t->file, chosen.file); }
static void choose(const item *t) {
    snprintf(chosen.file, sizeof chosen.file, "%s", t ? t->file : "");
    snprintf(chosen.key, sizeof chosen.key, "%s", t ? t->key : "");
}
static item *chosen_item(void) {
    for (int i = 0; i < nitems; i++) if (is_chosen(&items[i])) return &items[i];
    return NULL;
}
static void tell(const char *what, const item *t) { ipc_send("setting_%s %s\t%s", what, t->file, t->key); }

// Search

// All words of the query, in the name or the explanation; _ is like a space.
static int has(const char *text, const char *word, int n) {
    for (; *text; text++) {
        int i = 0;
        while (i < n && text[i] && tolower((unsigned char)(text[i] == '_' ? ' ' : text[i])) == tolower((unsigned char)word[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}
static int fits(const item *t) {
    if (only_changed && !is_changed(t)) return 0;
    for (const char *w = query.s; *w;) {
        w += strspn(w, " _");
        int n = strcspn(w, " _");
        int found = !n || has(t->key, w, n);
        for (int i = 0; !found && i < t->nabout; i++) found = has(t->about[i], w, n);
        if (!found) return 0;
        w += n;
    }
    return 1;
}
static void look(void) { for (int i = 0; i < nitems; i++) items[i].shown = fits(&items[i]); }
static int filtered(void) { return only_changed || query.len; }

static void searched(field *f) {
    (void)f;
    at.scroll = 0;
    look();
    sidebar_repaint_all();
}
static void typed(field *f) { (void)f; sidebar_repaint_all(); }

// From the plugin

static const char *keep(const json *j) { return j && j->text ? arena_copy(&mem, j->text, strlen(j->text)) : ""; }

// [[group, [[section, [[file, key, kind, value, default, [paragraph, ...], [[text, file], ...]], ...]], ...]], ...]
static int do_load(void *path) {
    arena in = { 0 }, before = mem;
    size_t len;
    char *text = file_read(&in, path, &len);
    remove(path);
    json *j = text ? json_read(&in, text) : NULL;
    if (!j) { arena_free(&in); return 0; }
    group *old_groups = groups; section *old_sections = sections;
    int nold = ngroups;
    mem = (arena){ 0 };
    items = NULL; sections = NULL; groups = NULL; order = NULL;
    nitems = nsections = ngroups = norder = 0;
    for (json *g = j->first; g; g = g->next) {
        if (!g->first || !g->first->next) continue;
        group made = { keep(g->first), nsections, 0, !loaded && !ngroups };
        const group *was = NULL;
        for (int i = 0; i < nold; i++) if (!strcmp(old_groups[i].name, made.name)) was = &old_groups[i];
        if (was) made.open = was->open;
        for (json *s = g->first->next->first; s; s = s->next) {
            if (!s->first || !s->first->next) continue;
            section part = { keep(s->first), nitems, 0, 0 };
            for (int i = 0; was && i < was->n; i++) if (!strcmp(old_sections[was->first + i].name, part.name)) part.open = old_sections[was->first + i].open;
            for (json *t = s->first->next->first; t; t = t->next) {
                json *v[7] = { 0 };
                int n = 0;
                for (json *x = t->first; x && n < 7; x = x->next) v[n++] = x;
                if (n < 7 || !v[2]->text) continue;
                item it = { .file = keep(v[0]), .key = keep(v[1]), .kind = *v[2]->text, .value = keep(v[3]), .was = v[4]->text ? keep(v[4]) : NULL };
                for (json *p = v[5]->first; p; p = p->next) {
                    arena_add(&mem, it.about, it.nabout) = keep(p);
                    it.tip = it.tip ? arena_text(&mem, "%s\n%s", it.tip, it.about[it.nabout - 1]) : it.about[0];
                }
                for (json *p = v[6]->first; p && it.nnotes < NOTES; p = p->next) {
                    if (!p->first || !p->first->next) continue;
                    it.notes[it.nnotes].text = keep(p->first);
                    it.notes[it.nnotes++].file = keep(p->first->next);
                }
                arena_add(&mem, items, nitems) = it;
                part.n++;
            }
            arena_add(&mem, sections, nsections) = part;
            made.n++;
        }
        arena_add(&mem, groups, ngroups) = made;
    }
    arena_free(&in);
    arena_free(&before);
    order = arena_get(&mem, (nitems + 1) * sizeof *order);
    loaded = 1;
    if (!chosen_item() && focus == IN_VALUE) focus = IN_LIST;
    look();
    sidebar_repaint_all();
    return 0;
}

static int do_show(void *unused) {
    (void)unused;
    if (!active_win) return 0;
    sidebar_blur();
    sidebar_show_mode(active_win, MODE_SETTINGS);
    settings_focus();
    keys_settle(active_win);
    sidebar_repaint_all();
    return 0;
}

// "Q file": see do_load. "Q": show the tab.
int settings_message(char *m) {
    if (*m != 'Q') return 0;
    post(m[1] == ' ' ? do_load : do_show, m[1] == ' ' ? m + 2 : "");
    return 1;
}

void settings_shown(void) { ipc_send("setting_ask "); }

// Drawing

static int id_of(const item *t, int action) { return A_ITEM + (int)(t - items) * ACTIONS + action; }

static void head(list *l, const char *name, double x, int open, int id, int changed, int n, int file) { // file: id of its button, or 0
    palette *c = &l->s->c;
    row w = row_next(l, id, 0, NULL);
    if (!w.seen) return;
    icon(l->ctx, open ? ICON_DOWN : ICON_RIGHT, x, w.r.t + (ROW_H - ICON_SIZE) / 2, c->dim);
    if (file && w.hot) row_button(l, &w, ICON_EDIT, file, "Open the Settings File");
    else if (!only_changed) row_end(l, &w, arena_text(&scratch, "%d", n), c->dim);
    x += NAME;
    if (changed && !open) fill(l->ctx, (rect){ 0, w.r.t, EDGE, w.r.b }, c->git_changed); // they are inside
    text(l->ctx, l->s->bold, ui_shorten(l->s->bold, name, w.right - x), x, floor(w.r.t + (ROW_H - shape(l->s->bold, "Ag")->h) / 2), x > 6 + NAME ? c->dim : c->fg);
}

static void frame(void *ctx, rect r, uint32_t border, uint32_t inside_) {
    fill(ctx, r, border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, inside_);
}

// What it is set to, at the right of its row, where it can be changed.
static void control(list *l, row *w, const item *t) {
    palette *c = &l->s->c;
    void *font = l->s->font;
    int id = id_of(t, ON_CONTROL);
    const char *tip = is_chosen(t) ? NULL : t->tip;
    if (t->kind == 'b') {
        rect b = { w->right - 14, w->r.t + 4, w->right, w->r.t + 18 };
        frame(l->ctx, b, ui_hot(b) ? c->accent : c->border, c->field);
        if (!strcmp(t->value, "true")) icon(l->ctx, ICON_CHECK, b.l - 1, b.t - 1, c->fg);
        ui_area(b, id, tip);
        w->right = b.l - 8;
    } else if (t->kind == 'u') row_end(l, w, ui_shorten(font, t->value, (w->right - BASE) / 2), c->dim);
    else if (t->kind == 'o') {
        char *shown = arena_text(&scratch, "%s", ui_shorten(font, t->value, (w->right - BASE) / 2));
        double x = floor(w->right - ui_width(font, shown));
        rect b = { x - 4, w->r.t, w->right + 4, w->r.b };
        row_end(l, w, shown, c->accent);
        if (ui_hot(b)) fill(l->ctx, (rect){ x, w->r.b - 4, b.r - 4, w->r.b - 3 }, c->accent);
        ui_area(b, id, "Edit in the File");
    } else {
        double room = fmin(t->kind == 'n' ? 64 : 130, floor((w->right - BASE) * .45));
        rect b = { w->right - room, w->r.t + 1, w->right, w->r.b - 1 };
        if (focus == IN_VALUE && is_chosen(t)) field_draw(l->ctx, &l->s->k, &value, b, 0, "", 1, A_VALUE);
        else {
            frame(l->ctx, b, ui_hot(b) ? c->accent : c->border, c->field);
            int more = t->kind == 'c' ? ICON_SIZE : 0;
            text(l->ctx, font, ui_shorten(font, t->value, room - 12 - more), b.l + 6, w->ty, c->fg);
            if (more) icon(l->ctx, ICON_DOWN, b.r - more - 2, w->r.t + (ROW_H - ICON_SIZE) / 2, c->dim);
            ui_area(b, id, tip);
        }
        w->right = b.l - 8;
    }
}

// A line under the chosen one; its last part can be a link.
static void line(list *l, const char *s, const char *link, int id) {
    palette *c = &l->s->c;
    row w = row_next(l, -1, 1, NULL);
    if (!w.seen) return;
    double wide = link ? ui_width(l->s->font, link) : 0;
    w.right -= wide ? wide + 8 : 0;
    double x = row_text(l, &w, s, BASE + STEP, c->dim);
    if (!link) return;
    x += x > BASE + STEP ? 8 : 0;
    rect b = { x, w.r.t, x + wide, w.r.b };
    text(l->ctx, l->s->font, link, x, w.ty, c->accent);
    if (ui_hot(b)) fill(l->ctx, (rect){ b.l, b.b - 4, b.r, b.b - 3 }, c->accent);
    ui_area(b, id, NULL);
}

static void draw_item(list *l, const item *t) {
    palette *c = &l->s->c;
    int open = is_chosen(t);
    double top = l->y;
    row w = row_next(l, id_of(t, ON_ROW), open, open ? NULL : t->tip);
    if (w.seen) {
        control(l, &w, t);
        row_text(l, &w, t->key, BASE + STEP, is_changed(t) ? c->git_changed : open || w.hot ? c->fg : mix(c->fg, c->dim, .35));
    }
    if (open) {
        for (int i = 0; i < t->nabout; i++)
            for (const char *s = t->about[i], *part; (part = row_wrap(l, &s, l->width - 14 - BASE - STEP));) line(l, part, NULL, 0);
        if (t->was) line(l, arena_text(&scratch, "Default: %s", t->was), "Set Back", id_of(t, ON_RESET));
        if (t->kind == 'u') line(l, "", "Remove", id_of(t, ON_RESET));
        for (int i = 0; i < t->nnotes; i++) line(l, t->notes[i].text, "Open", id_of(t, ON_NOTE + i));
    }
    if (is_changed(t)) {
        double a = fmax(top, l->top), b = fmin(l->y, l->end);
        if (a < b) fill(l->ctx, (rect){ 0, a, EDGE, b }, c->git_changed);
    }
    if (open && reveal) { // the name matters more than the end of a long explanation
        double by = fmin(top - l->top, fmax(0, l->y - l->end));
        if (top < l->top) by = top - l->top;
        reveal = 0;
        if (by) { at.scroll += by; at.content = fmax(at.content, at.scroll + at.shown); sidebar_repaint_all(); }
    }
}

void settings_draw(sidebar *s, void *ctx, double width, double height) {
    palette *c = &s->c;
    double right = width - ROW_PAD, y = STRIP_H + 8;
    if (!loaded) {
        static int asked;
        if (!asked++) settings_shown();
    }
    ui_begin(&settings_ui);
    int n = 0;
    for (int i = 0; i < nitems; i++) n += only_changed ? is_changed(&items[i]) : 1;
    field_draw(ctx, &s->k, &query, (rect){ ROW_PAD, y, right - 30, y + BOX_H }, 0, arena_text(&scratch, "Search %d settings", n), focus == IN_SEARCH, A_SEARCH);
    ui_button(ctx, &s->k, (rect){ right - 26, y, right, y + BOX_H }, ICON_FILTER, A_CHANGED, "Show Only What Is Changed", only_changed ? UI_ON : 0);
    y += BOX_H + 6;
    list l = rows_begin(s, ctx, &at, y, width, height);
    norder = 0;
    for (int g = 0; g < ngroups; g++) {
        int total = 0, changed = 0;
        for (int k = 0; k < groups[g].n; k++) for (int i = 0; i < sections[groups[g].first + k].n; i++) {
            item *t = &items[sections[groups[g].first + k].first + i];
            total += t->shown;
            changed += t->shown && is_changed(t);
        }
        if (!total) continue;
        int open = filtered() || groups[g].open;
        head(&l, groups[g].name, 6, open, A_GROUP + g, changed, total, A_FILE + g);
        for (int k = 0; open && k < groups[g].n; k++) {
            section *part = &sections[groups[g].first + k];
            int all = 0, set = 0, see = filtered() || part->open || !*part->name;
            for (int i = 0; i < part->n; i++) { all += items[part->first + i].shown; set += items[part->first + i].shown && is_changed(&items[part->first + i]); }
            if (!all) continue;
            if (*part->name) head(&l, part->name, BASE, see, A_SECTION + groups[g].first + k, set, all, 0);
            for (int i = 0; see && i < part->n; i++) {
                item *t = &items[part->first + i];
                if (!t->shown) continue;
                order[norder++] = part->first + i;
                draw_item(&l, t);
            }
        }
    }
    if (loaded && l.y == l.top - at.scroll) row_note(&l, "Nothing found.", c->dim);
    rows_end(&l, &at);
    ui_tooltip(ctx, &s->k, width, height);
}

// Changing

static void commit(void) { // the value that was typed
    if (focus != IN_VALUE) return;
    focus = IN_LIST;
    item *t = chosen_item();
    if (t && strcmp(value.s, t->value)) ipc_send("setting_set %s\t%s\t%s", t->file, t->key, value.s);
}

static void act(item *t) {
    switch (t->kind) {
    case 'b': tell("toggle", t); break;
    case 'c': focus = 0; tell("choose", t); break; // Sublime's list gets the keys
    case 'o': focus = 0; tell("open", t); break;
    case 'n': case 's':
        choose(t);
        field_set(&value, t->value);
        field_select_all(&value);
        focus = IN_VALUE;
    }
}
static void set_back(item *t) { if (is_changed(t)) tell(t->kind == 'u' ? "remove" : "reset", t); }

void settings_click(void *win, double x, double y, mouse_event m) {
    (void)win;
    int id = ui_at(&settings_ui, x, y);
    ui_press(&settings_ui);
    if (m.button != B_LEFT) return;
    if (id == A_VALUE && focus == IN_VALUE) { field_press(&value, x, m.mods & M_SHIFT); return; }
    commit();
    if (id == A_SEARCH) {
        field_press(&query, x, m.mods & M_SHIFT && focus == IN_SEARCH);
        focus = IN_SEARCH;
        return;
    }
    focus = IN_LIST;
    if (id == A_CHANGED) { only_changed = !only_changed; at.scroll = 0; look(); }
    else if (id >= A_ITEM) {
        item *t = &items[(id - A_ITEM) / ACTIONS];
        int what = (id - A_ITEM) % ACTIONS;
        if (what == ON_ROW) { choose(is_chosen(t) ? NULL : t); reveal = 1; }
        else if (what == ON_CONTROL) act(t);
        else if (what == ON_RESET) set_back(t);
        else { focus = 0; ipc_send("setting_open %s\t%s", t->notes[what - ON_NOTE].file, t->key); }
    }
    else if (id >= A_FILE) { focus = 0; ipc_send("setting_file %s", groups[id - A_FILE].name); }
    else if (id >= A_SECTION) sections[id - A_SECTION].open ^= !filtered();
    else if (id >= A_GROUP) groups[id - A_GROUP].open ^= !filtered();
}

void settings_wheel(event *e) { rows_wheel(&at, e); }

static void move(int by) {
    int i = 0;
    while (i < norder && !is_chosen(&items[order[i]])) i++;
    if (i == norder) i = by > 0 ? -1 : 0;
    i += by;
    if (i < 0) { settings_focus(); return; }
    if (i >= norder) return;
    choose(&items[order[i]]);
    reveal = 1;
}

static int list_key(uint32_t key) {
    item *t = chosen_item();
    switch (key) {
    case K_UP: move(-1); return 1;
    case K_DOWN: move(1); return 1;
    case K_TAB: case 9: settings_focus(); return 1;
    case K_ENTER: case ' ': case K_SPACE: if (t) act(t); return 1;
    case K_DELETE: if (t) set_back(t); return 1;
    case K_ESCAPE: focus = 0; return 1;
    }
    return key & 0x80000000 ? -1 : 1;
}

int settings_key(event *e) {
    if (!focus) return -1;
    key_event k = event_key(e);
    int plain = !(k.mods & (M_CTRL | M_ALT));
    if (focus == IN_LIST) {
        if (event_type(e) == EV_TEXT) return 1; // must not reach the editor
        return k.pressed && plain ? list_key(k.key) : -1;
    }
    if (event_type(e) == EV_KEY && k.pressed && plain) switch (k.key) {
    case K_ESCAPE: focus = focus == IN_VALUE ? IN_LIST : 0; return 1;
    case K_ENTER: if (focus == IN_VALUE) commit(); else { focus = IN_LIST; choose(NULL); move(1); } return 1;
    case K_DOWN: case K_TAB: case 9:
        if (focus == IN_VALUE) { commit(); if (k.key != K_DOWN) return 1; }
        else choose(NULL);
        focus = IN_LIST;
        move(1);
        return 1;
    case K_UP: if (focus == IN_VALUE) { commit(); move(-1); } return 1;
    }
    return focus == IN_VALUE ? field_key(&value, e, typed) : field_key(&query, e, searched);
}

void settings_focus(void) {
    focus = IN_SEARCH;
    field_select_all(&query);
}
int settings_has_focus(void) { return focus != 0; }
int settings_blur(void) {
    int had = focus != 0;
    commit();
    focus = 0;
    return had;
}
