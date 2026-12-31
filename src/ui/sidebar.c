#include "sidebar.h"
#include "problems.h"
#include "references.h"
#include "run.h"
#include "search.h"
#include "settings.h"
#include "ui.h"
#include <math.h>

enum { MAX_BARS = 32 };
static const struct { int icon; const char *name; } modes[MODES] = {
    { ICON_FOLDER, "Files" }, { ICON_SEARCH, "Search" }, { ICON_RUN_DEBUG, "Run and Debug" }, { ICON_WARNING, "Problems" },
    { ICON_GEAR, "Settings" },
    { ICON_REFERENCES, "References" }, // only while there are some
};
static ui_state tabs = { .hot = -1, .repaint = sidebar_repaint_all };
static void *tabs_win; // with the mouse
static sidebar bars[MAX_BARS];

static sidebar *sidebar_of(char *box) {
    for (int i = 0; i < MAX_BARS; i++) if (bars[i].box == box) return &bars[i];
    return NULL;
}

// Takes a place in the list when it is first drawn: before that its window, which gives the place back, is not known.
static sidebar *sidebar_for(char *box) {
    if (!is_side_bar(box)) return NULL;
    sidebar *s = sidebar_of(box);
    if (!s && (s = sidebar_of(NULL))) *s = (sidebar){ .box = box };
    return s;
}

static int tabs_of(const sidebar *s) { return references_any(s->win) ? MODES : MODE_REFERENCES; }
static rect tab_rect(const sidebar *s, int i) {
    double l = (i > MODE_SETTINGS ? i - 1 : i) * s->tab_w + (i > MODE_PROBLEMS ? s->count_w : 0);
    if (i == MODE_SETTINGS) l = fmax(s->tabs_w, bounds(s->box)->r - bounds(s->box)->l - s->tab_w);
    return (rect){ l, 0, l + s->tab_w + (i == MODE_PROBLEMS ? s->count_w : 0), STRIP_H };
}

static ctl_layout_fn *orig_box_layout;
static void box_layout(void *box) {
    orig_box_layout(box);
    sidebar *s = sidebar_of(box);
    char *files = is_side_bar(box) ? child(box) : NULL;
    if (!is_control(files)) return;
    rect r = *bounds(files);
    double w = r.r - r.l;
    r.t += STRIP_H;
    if (s && s->mode != MODE_FILES) { r.l = -10000; r.r = r.l + w; } // parked out of view
    if (r.b < r.t) r.b = r.t;
    set_bounds(files, r);
}

enum { ANY_LABEL, HEADING, ENTRY };

// First label of a kind below a control, in no particular order on screen.
static char *find_label(char *c, int depth, int kind) {
    if (!is_control(c)) return NULL;
    if (is_label(c)) return kind == ANY_LABEL || is_heading(c) == (kind == HEADING) ? c : NULL;
    if (!depth) return NULL;
    char *found = NULL;
    int i = 0;
    for (char *k = child(c); !found && is_control(k) && i++ < 200; k = sibling(k)) found = find_label(k, depth - 1, kind);
    return found;
}

// Borrow fonts and colors from native labels, so themes apply. What the tree
// holds varies (folders, open files, groups, nothing), so look for labels.
static void sidebar_style(sidebar *s, uint32_t bg) {
    char *up = parent(s->box);
    char *title = find_label(child(s->box), 7, HEADING), *row = find_label(child(s->box), 7, ENTRY);
    if (!title && !row && !s->font) title = up ? find_label(last_child(up), 4, ANY_LABEL) : NULL; // status bar
    if (!title) title = row;
    if (!row) row = title;
    if (!title) return;
    if (s->font && row == title && is_heading(title)) return; // no entries now: keep what we had
    uint32_t heading = label_color(title), entry = label_color(row);
    if (bg >> 24 < 200) bg = s->bg ? s->bg : contrast(entry, 0xff000000) > contrast(entry, 0xffffffff) ? 0xff000000 : 0xffffffff;
    // A selected entry is brighter than the rest; keep the calmer color.
    if (heading != s->heading || bg != s->bg || contrast(entry, bg) < contrast(s->entry, bg)) s->entry = entry;
    s->heading = heading;
    s->bg = bg;
    s->bold = label_font(title);
    s->font = label_font(row);
    s->c = palette_make(bg, s->entry);
}

static ctl_draw_fn *orig_box_draw;
static void box_draw(void *box, void *ctx, void *rects, int n, rect area) {
    last_fill = 0;
    orig_box_draw(box, ctx, rects, n, area);
    uint32_t bg = last_fill;
    sidebar *s = sidebar_for(box);
    if (!s) return;
    s->win = cur_win;
    sidebar_style(s, bg);
    if (!s->bold || !s->font) return;
    board *b = problems_in(s->win);
    int count = b->errors ? b->errors : b->warnings;
    char *shown = !count ? "" : count > 99 ? "99+" : arena_text(&scratch, "%d", count);
    double width = bounds(box)->r - bounds(box)->l;
    s->count_w = count ? ceil(ui_width(s->font, shown)) + 3 : 0;
    double pad = fmax(0, fmin(11, floor(((width - s->count_w) / tabs_of(s) - ICON_SIZE) / 2)));
    s->tab_w = ICON_SIZE + 2 * pad;
    s->tabs_w = tab_rect(s, tabs_of(s) > MODE_REFERENCES ? MODE_REFERENCES : MODE_PROBLEMS).r;
    for (int i = 0; i < tabs_of(s); i++) {
        rect r = tab_rect(s, i);
        r.b--;
        if (s->hover == i + 1) fill(ctx, r, s->c.row);
        icon(ctx, modes[i].icon, r.l + pad, (STRIP_H - ICON_SIZE) / 2, s->mode == i ? s->c.fg : s->c.dim);
        if (s->mode == i) fill(ctx, (rect){ r.l + pad - 4, STRIP_H - 3, r.r - pad + 4, STRIP_H - 1 }, s->c.accent);
    }
    text(ctx, s->font, shown, tab_rect(s, MODE_PROBLEMS).r - pad - s->count_w + 3, floor((STRIP_H - shape(s->font, "0")->h) / 2), b->errors ? s->c.git_conflict : s->c.git_changed);
    fill(ctx, (rect){ 0, STRIP_H - 1, width, STRIP_H }, s->c.border);
    if (s->mode == MODE_SEARCH) search_draw(s, ctx, width, bounds(box)->b - bounds(box)->t);
    if (s->mode == MODE_RUN) run_draw(s, ctx, width, bounds(box)->b - bounds(box)->t);
    if (s->mode == MODE_PROBLEMS) problems_draw(s, ctx, width, bounds(box)->b - bounds(box)->t);
    if (s->mode == MODE_SETTINGS) settings_draw(s, ctx, width, bounds(box)->b - bounds(box)->t);
    if (s->mode == MODE_REFERENCES) references_draw(s, ctx, width, bounds(box)->b - bounds(box)->t);
}

void sidebar_draw_tip(void *win, void *ctx) {
    for (int i = 0; i < MAX_BARS && win == tabs_win; i++) {
        sidebar *s = &bars[i];
        if (!s->box || s->win != win || !s->font || !parent(s->box) || bounds(s->box)->r <= 0) continue;
        rect up = *bounds(parent(s->box)), b = *bounds(s->box);
        double x = up.l + b.l, y = up.t + b.t;
        ui_begin(&tabs);
        for (int k = 0; k < tabs_of(s); k++) {
            rect r = tab_rect(s, k);
            ui_area((rect){ x + r.l, y, x + r.r, y + r.b }, k, modes[k].name);
        }
        ui_tooltip(ctx, &s->k, up.r, up.b);
    }
}

static void sidebar_set_mode(sidebar *s, int mode) {
    if (s->mode == mode) return;
    if (mode == MODE_REFERENCES) s->before = s->mode;
    s->mode = mode;
    if (mode == MODE_SETTINGS) settings_shown();
    mark_layout(s->box);
    repaint(s->win);
}

int sidebar_event(void *win, event *e) {
    static void *pressed;
    int type = event_type(e);
    mouse_event m = event_mouse(e);
    for (int i = 0; i < MAX_BARS; i++) {
        sidebar *s = &bars[i];
        if (!s->box || s->win != win) continue;
        if (type == EV_CLOSED) {
            sidebar_blur();
            memset(s, 0, sizeof *s);
            continue;
        }
        char *up = parent(s->box);
        if (!up || bounds(s->box)->r <= 0) continue; // hidden
        if (type == EV_KEY || type == EV_TEXT) {
            int r = s->mode == MODE_SEARCH ? search_key(e) : s->mode == MODE_RUN ? run_key(e) : s->mode == MODE_REFERENCES ? references_key(win, e) : s->mode == MODE_SETTINGS ? settings_key(e) : -1;
            if (r > 0) repaint(win);
            return r;
        }
        if (type != EV_BUTTON && type != EV_MOTION && type != EV_WHEEL) continue;
        if (type == EV_BUTTON && !m.pressed && pressed == s->box) { pressed = NULL; field_release(); return 1; }
        rect b = *bounds(s->box);
        double x = m.x - bounds(up)->l - b.l, y = m.y - bounds(up)->t - b.t;
        int search = s->mode == MODE_SEARCH, ours = s->mode != MODE_FILES;
        ui_state *ui = search ? &search_ui : s->mode == MODE_REFERENCES ? references_ui(win) : s->mode == MODE_SETTINGS ? &settings_ui : s->mode == MODE_RUN ? &run_in(win)->ui : &problems_in(win)->ui;
        // Leave the right edge to Sublime: that is the resize handle.
        int in = x >= 0 && x < b.r - b.l - 6 && y >= 0 && y < (ours ? b.b - b.t : STRIP_H);
        int tab = 0;
        for (int k = 0; in && y < STRIP_H && k < tabs_of(s); k++) if (x >= tab_rect(s, k).l && x < tab_rect(s, k).r) tab = k + 1;
        if (type == EV_MOTION) { tabs_win = win; ui_move(&tabs, m.x, m.y); }
        else ui_press(&tabs);
        if (tab != s->hover) { s->hover = tab; repaint(win); }
        if (type == EV_MOTION && ours && pressed != s->box && ui_move(ui, in ? x : -1, in ? y : -1)) repaint(win);
        if (type == EV_WHEEL && in && ours) {
            if (search) search_wheel(e);
            else if (s->mode == MODE_REFERENCES) references_wheel(win, e);
            else if (s->mode == MODE_SETTINGS) settings_wheel(e);
            else rows_wheel(s->mode == MODE_RUN ? &run_in(win)->at : &problems_in(win)->at, e);
            repaint(win);
            return 1;
        }
        if (type == EV_MOTION && pressed == s->box) {
            if (ours && field_drag(x)) repaint(win);
            return 1;
        }
        if (type != EV_BUTTON || !m.pressed) continue;
        if (!in) { if (sidebar_blur()) repaint(win); continue; }
        pressed = s->box;
        if (m.button == 1) {
            if (tab) { sidebar_blur(); sidebar_set_mode(s, tab - 1); }
            if (tab - 1 == MODE_SEARCH) search_focus();
            else if (tab - 1 == MODE_REFERENCES) references_focus(win);
            else if (tab - 1 == MODE_SETTINGS) settings_focus();
            else if (search) search_click(x, y, m.mods);
        }
        if (s->mode == MODE_RUN && !tab) run_click(win, x, y, m);
        if (s->mode == MODE_PROBLEMS && !tab) problems_click(win, x, y, m);
        if (s->mode == MODE_SETTINGS && !tab) settings_click(win, x, y, m);
        if (s->mode == MODE_REFERENCES && !tab) references_click(win, x, y, m);
        repaint(win);
        return 1;
    }
    return -1;
}

skin ui_skin(void *win, char *editor) {
    for (int i = 0; i < MAX_BARS; i++) {
        sidebar *s = &bars[i];
        if (!s->box || s->win != win || !s->bg) continue;
        uint32_t bg = theme_fill(s->box); // it may be hidden, or drawn after this, and the theme have changed
        sidebar_style(s, bg >> 24 >= 200 ? bg : s->bg);
        if (s->font) return s->k;
    }
    return (skin){ editor ? ui_font(editor) : NULL, palette_make(scheme_bg, scheme_fg) }; // it was never shown
}

static ctl_draw_fn *orig_thumb_draw;
static void thumb_draw(void *thumb, void *ctx, void *rects, int n, rect area) {
    last_fill = 0;
    orig_thumb_draw(thumb, ctx, rects, n, area);
    if (last_fill >> 24) theme_thumb = last_fill;
}

void sidebar_show_mode(void *win, int mode) {
    for (int i = 0; i < MAX_BARS; i++)
        if (bars[i].box && bars[i].win == win) sidebar_set_mode(&bars[i], mode);
}

void sidebar_leave_mode(void *win, int mode) {
    for (int i = 0; i < MAX_BARS; i++)
        if (bars[i].box && bars[i].win == win && bars[i].mode == mode) sidebar_set_mode(&bars[i], bars[i].before);
}

int sidebar_has_focus(void) { return search_has_focus() || references_has_focus() || settings_has_focus() || run_typing.what != T_NOTHING; }
int sidebar_blur(void) { return search_blur() | references_blur() | settings_blur() | run_blur(); }

void sidebar_repaint_all(void) {
    for (int i = 0; i < MAX_BARS; i++)
        if (bars[i].box && bars[i].win) repaint(bars[i].win);
}

int sidebar_install(void) {
    return host_hook_boxes(box_draw, &orig_box_draw, box_layout, &orig_box_layout) || host_hook_thumbs(thumb_draw, &orig_thumb_draw);
}
