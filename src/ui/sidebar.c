#include "sidebar.h"
#include "search.h"
#include "ui.h"

enum { MAX_BARS = 32 };
static const char *const mode_names[] = { "Files", "Search" };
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
static void box_draw(void *box, void *ctx) {
    last_fill = 0;
    orig_box_draw(box, ctx);
    uint32_t bg = last_fill;
    sidebar *s = sidebar_for(box);
    if (!s) return;
    s->win = cur_win;
    sidebar_style(s, bg);
    if (!s->bold || !s->font) return;
    double x = 0, width = bounds(box)->r - bounds(box)->l;
    for (int i = 0; i < 2; i++) {
        run *r = shape(s->bold, mode_names[i]);
        s->tab_w[i] = r->w + 28;
        if (s->hover == i + 1) fill(ctx, (rect){ x, 0, x + s->tab_w[i], STRIP_H - 1 }, s->c.row);
        text(ctx, s->bold, mode_names[i], x + 14, (STRIP_H - r->h) / 2, s->mode == i ? s->c.fg : s->c.dim);
        if (s->mode == i) fill(ctx, (rect){ x + 10, STRIP_H - 3, x + s->tab_w[i] - 10, STRIP_H - 1 }, s->c.accent);
        x += s->tab_w[i];
    }
    fill(ctx, (rect){ 0, STRIP_H - 1, width, STRIP_H }, s->c.border);
    if (s->mode == MODE_SEARCH) search_draw(s, ctx, width, bounds(box)->b - bounds(box)->t);
}

static void sidebar_set_mode(sidebar *s, int mode) {
    if (s->mode == mode) return;
    s->mode = mode;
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
            search_blur();
            memset(s, 0, sizeof *s);
            continue;
        }
        char *up = parent(s->box);
        if (!up || bounds(s->box)->r <= 0) continue; // hidden
        if (type == EV_KEY || type == EV_TEXT) {
            int r = s->mode == MODE_SEARCH ? search_key(e) : -1;
            if (r > 0) repaint(win);
            return r;
        }
        if (type != EV_BUTTON && type != EV_MOTION && type != EV_WHEEL) continue;
        if (type == EV_BUTTON && !m.pressed && pressed == s->box) { pressed = NULL; field_release(); return 1; }
        rect b = *bounds(s->box);
        double x = m.x - bounds(up)->l - b.l, y = m.y - bounds(up)->t - b.t;
        int search = s->mode == MODE_SEARCH;
        // Leave the right edge to Sublime: that is the resize handle.
        int in = x >= 0 && x < b.r - b.l - 6 && y >= 0 && y < (search ? b.b - b.t : STRIP_H);
        int tab = !in || y >= STRIP_H ? 0 : x < s->tab_w[0] ? 1 : x < s->tab_w[0] + s->tab_w[1] ? 2 : 0;
        if (tab != s->hover) { s->hover = tab; repaint(win); }
        if (type == EV_MOTION && search && pressed != s->box && ui_move(&search_ui, in ? x : -1, in ? y : -1)) repaint(win);
        if (type == EV_WHEEL && in && search) {
            search_wheel(e);
            repaint(win);
            return 1;
        }
        if (type == EV_MOTION && pressed == s->box) {
            if (search && field_drag(x)) repaint(win);
            return 1;
        }
        if (type != EV_BUTTON || !m.pressed) continue;
        if (!in) { if (search_blur()) repaint(win); continue; }
        pressed = s->box;
        if (m.button == 1) {
            if (tab) { search_blur(); sidebar_set_mode(s, tab - 1); }
            if (tab - 1 == MODE_SEARCH) search_focus();
            else if (search) search_click(x, y, m.mods);
        }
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
static void thumb_draw(void *thumb, void *ctx) {
    last_fill = 0;
    orig_thumb_draw(thumb, ctx);
    if (last_fill >> 24) theme_thumb = last_fill;
}

void sidebar_show_mode(void *win, int mode) {
    for (int i = 0; i < MAX_BARS; i++)
        if (bars[i].box && bars[i].win == win) sidebar_set_mode(&bars[i], mode);
}

void sidebar_repaint_all(void) {
    for (int i = 0; i < MAX_BARS; i++)
        if (bars[i].box && bars[i].win) repaint(bars[i].win);
}

int sidebar_install(void) {
    return host_hook_boxes(box_draw, &orig_box_draw, box_layout, &orig_box_layout) || host_hook_thumbs(thumb_draw, &orig_thumb_draw);
}
