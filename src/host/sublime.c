// Calls into Sublime Text, and hooks in its vtables.
#include "build.h"
#include "os.h"
#include "str.h"

uintptr_t base;
void *cur_win;

static int is_a(void *ctl, uintptr_t vt) { return AT(uintptr_t, ctl, 0) == base + vt; }

// Vtable slots we rely on. If any holds something else, this is another build.
static const struct { uintptr_t vt; int slot; uintptr_t fn; } known[] = {
    { RVA_WINDOW_VT, SLOT_DRAW, RVA_DRAW }, { RVA_WINDOW_VT2, SLOT_DRAW2, RVA_DRAW_THUNK },
    { RVA_WINDOW_VT, SLOT_EVENT, RVA_EVENT }, { RVA_WINDOW_VT2, SLOT_EVENT2, RVA_EVENT_THUNK },
    { RVA_SKIA_VT, SLOT_FILL, RVA_SKIA_FILL }, { RVA_GL_VT, SLOT_FILL, RVA_GL_FILL },
    { RVA_PANE_VT, SLOT_CTL_DRAW, RVA_PANE_DRAW }, { RVA_LABEL_VT, SLOT_CTL_DRAW, RVA_LABEL_DRAW },
    { RVA_BOX_VT, SLOT_CTL_DRAW, RVA_BOX_DRAW }, { RVA_BOX_VT, SLOT_LAYOUT, RVA_BOX_LAYOUT },
    { RVA_EDIT_WINDOW_VT, SLOT_CTL_DRAW, RVA_EDIT_WINDOW_DRAW }, { RVA_EDIT_WINDOW_VT, SLOT_LAYOUT, RVA_EDIT_WINDOW_LAYOUT },
    { RVA_THUMB_VT, SLOT_CTL_DRAW, RVA_BOX_DRAW }, { RVA_ROW_VT, SLOT_CTL_DRAW, RVA_ROW_DRAW },
    { RVA_BOX_VT, 0, RVA_CONTROL_SLOT0 }, { RVA_HEADING_VT, 0, RVA_CONTROL_SLOT0 },
    { RVA_STATUS_BAR_VT, 0, RVA_CONTROL_SLOT0 }, { RVA_TAB_VT, 0, RVA_CONTROL_SLOT0 }, { RVA_COMPLETIONS_VT, 0, RVA_CONTROL_SLOT0 }, { RVA_TAB_CLOSE_VT, 0, RVA_CONTROL_SLOT0 },
    { RVA_SHEET_BOX_VT, SLOT_LAYOUT, RVA_SHEET_BOX_LAYOUT }, { RVA_SHEET_BOX_VT, SLOT_CTL_DRAW_AFTER, RVA_SHEET_BOX_DRAW_AFTER }, { RVA_SHEET_TEXT_VT, SLOT_CTL_DRAW, RVA_SHEET_TEXT_DRAW }, { RVA_SHEET_TEXT_VT, SLOT_CTL_DRAW_AFTER, RVA_SHEET_TEXT_DRAW_AFTER },
    { RVA_SHEET_VT, SLOT_SHEET_FREE, RVA_SHEET_FREE },
    { RVA_SEARCH_TASK_VT, SLOT_TASK_RUN, RVA_SEARCH_TASK_RUN }, { RVA_REPLACE_VT, SLOT_SEARCH_RESULT, RVA_REPLACE_RESULT },
    { RVA_REPLACE_VT, SLOT_SEARCH_DONE, RVA_REPLACE_DONE },
};

static int hook(uintptr_t vt, int slot, void *fn, void *orig) {
    void **p = (void **)(base + vt) + slot;
    if (orig) *(void **)orig = *p;
    return os_patch(p, fn);
}

typedef void fill_fn(void *ctx, rect r, paint p);
static fill_fn *skia_fill, *gl_fill;
static void on_skia_fill(void *ctx, rect r, paint p) { memcpy(&last_fill, p.color, 4); skia_fill(ctx, r, p); }
static void on_gl_fill(void *ctx, rect r, paint p) { memcpy(&last_fill, p.color, 4); gl_fill(ctx, r, p); }

int host_attach(void) {
    size_t size;
    if (!os_is_program(HOST_PROGRAM)) return 0;
    base = os_image(&size);
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
        uintptr_t slot = known[i].vt + known[i].slot * sizeof(void *);
        if (slot + sizeof(void *) <= size && AT(uintptr_t, base, slot) == base + known[i].fn) continue;
        fprintf(stderr, "[stmod] unsupported build, disabled\n");
        return 0;
    }
    return !hook(RVA_SKIA_VT, SLOT_FILL, on_skia_fill, &skia_fill) && !hook(RVA_GL_VT, SLOT_FILL, on_gl_fill, &gl_fill);
}

// Windows. Sublime also calls these through a second base class, which sees the
// object some bytes in; its functions only undo that, so we do it here instead.
typedef void draw_fn(void *win, void *ctx, void *rects, int n, rect area);
typedef int event_fn(void *win, event *e);
static draw_fn *orig_draw;
static event_fn *orig_event;
static window_hooks hooks;

// Only keys and buttons come with modifiers, so moves and the wheel get the latest.
uint32_t mods_held;
static void keep_mods(const event *e) {
    if (e->type == EV_BUTTON) mods_held = e->mouse.mods;
    if (e->type != EV_KEY) return;
    key_event k = event_key(e);
    mods_held = k.key == K_CTRL && k.pressed ? k.mods | M_CTRL : k.key == K_CTRL ? k.mods & ~M_CTRL : k.mods;
}

static void on_draw(void *win, void *ctx, void *rects, int n, rect area) {
    void *prev = cur_win;
    cur_win = win;
    orig_draw(win, ctx, rects, n, area);
    if (ctx) hooks.draw(win, ctx);
    cur_win = prev;
}
static void on_draw2(void *w, void *ctx, void *rects, int n, rect area) { on_draw((char *)w - AT_WINDOW_VT2, ctx, rects, n, area); }
static int on_event(void *win, event *e) { keep_mods(e); return hooks.event(win, e); }
static int on_event2(void *w, event *e) { return on_event((char *)w - AT_WINDOW_VT2, e); }

int host_hook_windows(window_hooks h) {
    hooks = h;
    return hook(RVA_WINDOW_VT, SLOT_EVENT, on_event, &orig_event) || hook(RVA_WINDOW_VT2, SLOT_EVENT2, on_event2, NULL) ||
           hook(RVA_WINDOW_VT, SLOT_DRAW, on_draw, &orig_draw) || hook(RVA_WINDOW_VT2, SLOT_DRAW2, on_draw2, NULL);
}

int host_hook_panes(ctl_draw_fn *draw, ctl_draw_fn **orig) { return hook(RVA_PANE_VT, SLOT_CTL_DRAW, draw, orig); }

int host_hook_boxes(ctl_draw_fn *draw, ctl_draw_fn **orig, ctl_layout_fn *layout, ctl_layout_fn **orig_layout) {
    return hook(RVA_BOX_VT, SLOT_CTL_DRAW, draw, orig) || hook(RVA_BOX_VT, SLOT_LAYOUT, layout, orig_layout);
}

int host_hook_editor(ctl_draw_fn *draw, ctl_draw_fn **orig, ctl_layout_fn *layout, ctl_layout_fn **orig_layout) {
    return hook(RVA_EDIT_WINDOW_VT, SLOT_CTL_DRAW, draw, orig) || hook(RVA_EDIT_WINDOW_VT, SLOT_LAYOUT, layout, orig_layout);
}

enum { MAX_GONE = 3 };
static void (*orig_sheet_free)(void *), (*sheet_gone[MAX_GONE])(void *);
static void on_sheet_free(void *sheet) {
    for (int i = 0; i < MAX_GONE; i++) if (sheet_gone[i]) sheet_gone[i](sheet);
    orig_sheet_free(sheet);
}
int host_on_sheet_gone(void (*fn)(void *)) {
    int i = 0;
    while (i < MAX_GONE && sheet_gone[i]) i++;
    if (i == MAX_GONE) return -1;
    sheet_gone[i] = fn;
    return i ? 0 : hook(RVA_SHEET_VT, SLOT_SHEET_FREE, on_sheet_free, &orig_sheet_free);
}

int host_hook_sheets(ctl_layout_fn *box, ctl_layout_fn **orig_box, ctl_draw_fn *text, ctl_draw_fn **orig_text) {
    return hook(RVA_SHEET_BOX_VT, SLOT_LAYOUT, box, orig_box) || hook(RVA_SHEET_TEXT_VT, SLOT_CTL_DRAW, text, orig_text);
}
int host_hook_thumbs(ctl_draw_fn *draw, ctl_draw_fn **orig) { return hook(RVA_THUMB_VT, SLOT_CTL_DRAW, draw, orig); }
int host_hook_rows(ctl_draw_fn *draw, ctl_draw_fn **orig) { return hook(RVA_ROW_VT, SLOT_CTL_DRAW, draw, orig); }
int host_hook_text_over(ctl_draw_fn *draw, ctl_draw_fn **orig) { return hook(RVA_SHEET_TEXT_VT, SLOT_CTL_DRAW_AFTER, draw, orig); }

void text_draw_at(void *ctl, void *ctx, rect to, double y) {
    void **vt = AT(void **, ctx, 0);
    ((void (*)(void *, int))vt[SLOT_SAVE])(ctx, 0);
    ((void (*)(void *, rect))vt[SLOT_CLIP])(ctx, to);
    ((void (*)(void *, double, double))vt[SLOT_MOVE])(ctx, 0, to.t - y);
    FN(ctl_draw_fn *, RVA_SHEET_TEXT_DRAW)(ctl, ctx, NULL, 0, (rect){ to.l, y, to.r, y + to.b - to.t });
    ((void (*)(void *))vt[SLOT_RESTORE])(ctx);
}
int host_hook_sheet_draw(ctl_draw_fn *draw, ctl_draw_fn **orig) { return hook(RVA_SHEET_BOX_VT, SLOT_CTL_DRAW_AFTER, draw, orig); }

int event_type(const event *e) { return e->type; }
mouse_event event_mouse(const event *e) {
    return (mouse_event){ e->mouse.x, e->mouse.y, e->mouse.button, e->mouse.pressed, e->type == EV_BUTTON ? e->mouse.mods : mods_held };
}
key_event event_key(const event *e) { return (key_event){ e->key.code, e->key.key, e->key.mods, (e->key.code & 0xff) != 0 }; }
double event_wheel(const event *e) { return e->mouse.wheel; }
int event_pass(void *win, event *e) { return orig_event(win, e); }

int event_pass_at(void *win, event *e, double x, double y) {
    double x0 = e->mouse.x, y0 = e->mouse.y;
    e->mouse.x = x; e->mouse.y = y;
    int res = orig_event(win, e);
    e->mouse.x = x0; e->mouse.y = y0;
    return res;
}

void event_fake_motion(void *win, double x, double y) {
    event e = { .type = EV_MOTION };
    e.mouse.x = x; e.mouse.y = y;
    orig_event(win, &e);
}

uint32_t last_fill;
uint32_t theme_fill(void *box) { // the top layer that is not see-through; alpha is its opacity
    for (int i = LAYERS - 1; i >= 0; i--) {
        float opacity = AT(float, box, AT_LAYER_OPACITY + i * LAYER_SIZE);
        if (opacity > 0.01 && opacity <= 1) return (AT(uint32_t, box, AT_LAYER_TINT + i * LAYER_SIZE) & 0xffffff) | (uint32_t)(opacity * 255 + 0.5) << 24;
    }
    return 0;
}

void fill(void *ctx, rect r, uint32_t c) {
    paint p = { .color = { c, c >> 8, c >> 16, c >> 24 } };
    (*(fill_fn ***)ctx)[SLOT_FILL](ctx, r, p);
}

uint32_t with_alpha(uint32_t c, double a) {
    return (c & 0xffffff) | (uint32_t)((c >> 24) * a) << 24;
}

void *font_load(const char *face, double size, int style) {
    return FN(void *(*)(const char *, int, float), RVA_LOAD_FONT)(face, style, size);
}

static struct { uint64_t key; run *r; } runs[4096]; // key: hash of the font and the text

run *shape(void *font, const char *str) {
    typedef run *shape_fn(void *, const char *, size_t);
    uint64_t key = hash_text(hash_bytes(0, &font, sizeof font), str);
    int i = key % 4096;
    if (runs[i].r && runs[i].key == key) return runs[i].r;
    if (runs[i].r) FN(void (*)(void *), RVA_FREE)(runs[i].r);
    void *shaper = AT(void *, font, AT_FONT_SHAPER);
    runs[i].key = key;
    runs[i].r = (*(shape_fn ***)shaper)[SLOT_SHAPE](shaper, str, strlen(str));
    return runs[i].r;
}

void text(void *ctx, void *font, const char *str, double x, double y, uint32_t rgba) {
    typedef void text_fn(void *, void *, uint32_t, run *, int, double, double);
    if (*str) (*(text_fn ***)ctx)[SLOT_TEXT](ctx, font, rgba, shape(font, str), 0, x, y);
}

// The context holds the current translation and scale while a control draws.
int ctx_transform(void *ctx, double out[4]) {
    int off = is_a(ctx, RVA_GL_VT) ? AT_GL_TRANSFORM : is_a(ctx, RVA_SKIA_VT) ? AT_SKIA_TRANSFORM : 0;
    if (off) memcpy(out, (char *)ctx + off, 4 * sizeof(double));
    return off;
}

const char *ctx_name(void *ctx) { return is_a(ctx, RVA_GL_VT) ? "opengl" : "software"; }

static void *native(void *win) {
    void *platform = AT(void *, win, AT_WINDOW_PLATFORM);
    return platform ? AT(void *, platform, AT_PLATFORM_NATIVE) : NULL;
}
int window_has_focus(void *win) { return native(win) && os_has_focus(native(win)); }
void repaint(void *win) { if (native(win)) os_redraw(native(win)); }
void host_cursor(void *win, int cursor) {
    static const char *const names[] = { NULL, "row-resize", "col-resize", "default", "text" };
    if (native(win)) os_cursor(native(win), names[cursor]);
}
void repaint_area(void *win, rect r) {
    int x = r.l, y = r.t;
    if (native(win)) os_redraw_area(native(win), x, y, (int)r.r + 1 - x, (int)r.b + 1 - y);
}

rect *bounds(void *ctl) { return &AT(rect, ctl, AT_BOUNDS); }
char *parent(void *ctl) { return AT(char *, ctl, AT_PARENT); }
char *child(void *ctl) { return AT(char *, ctl, AT_CHILD); }
char *last_child(void *ctl) { return AT(char *, ctl, AT_LAST_CHILD); }
char *sibling(void *ctl) { return AT(char *, ctl, AT_SIBLING); }
int is_control(void *c) { return c && **(uintptr_t **)c == base + RVA_CONTROL_SLOT0; }
void set_bounds(void *ctl, rect r) { FN(void (*)(void *, rect), RVA_SET_BOUNDS)(ctl, r); }
void mark_layout(void *ctl) { FN(void (*)(void *), RVA_MARK_LAYOUT)(ctl); }

char *window_editor(void *ctl) {
    char *c = ctl;
    while (is_control(c) && !is_a(c, RVA_EDIT_WINDOW_VT)) c = parent(c);
    return is_control(c) ? c : NULL;
}
char *editor_panes(void *editor) { return AT(char *, editor, AT_PANES); }
void *host_focus(void *win) {
    char *c = AT(char *, win, AT_WINDOW_ROOT), *in;
    while (is_control(c) && is_control(in = AT(char *, c, AT_FOCUS))) c = in;
    return c;
}
static char *editor_in(void *win) {
    char *c = child(AT(char *, win, AT_WINDOW_ROOT));
    while (is_control(c) && !is_a(c, RVA_EDIT_WINDOW_VT)) c = sibling(c);
    return is_control(c) ? c : NULL;
}
static char *idle_control(void *win) { // the side bar if there is no status bar
    char *editor = editor_in(win), *c = editor ? child(editor) : NULL;
    while (is_control(c) && !is_a(c, RVA_STATUS_BAR_VT)) c = sibling(c);
    return is_control(c) ? c : editor ? AT(char *, editor, AT_SIDE_BAR) : NULL;
}
int side_bar_shown(void *win) { // hidden, it is just left of the window
    char *editor = editor_in(win), *box = editor ? AT(char *, editor, AT_SIDE_BAR) : NULL;
    return is_control(box) && bounds(box)->r > 0;
}
static void set_focus(void *ctl) { if (is_control(ctl)) FN(void (*)(void *, void *), RVA_SET_FOCUS)(ctl, NULL); }
void focus_take(void *win) { set_focus(idle_control(win)); }
int focus_is_ours(void *win) { return host_focus(win) == idle_control(win); }
void focus_return(void *win) { // every control remembers which one in it had the focus
    char *editor = editor_in(win), *c = editor ? editor_panes(editor) : NULL, *in;
    while (is_control(c) && is_control(in = AT(char *, c, AT_FOCUS))) c = in;
    set_focus(c);
}
char *pane_tabs(void *pane) { return AT(char *, pane, AT_PANE_TABS); }

rect place(void *ctl) {
    rect r = *bounds(ctl);
    for (char *c = parent(ctl); is_control(c); c = parent(c)) {
        rect p = *bounds(c);
        r.l += p.l; r.r += p.l; r.t += p.t; r.b += p.t;
    }
    return r;
}

rect host_room(void *win) {
    char *editor = editor_in(win), *panes = editor ? editor_panes(editor) : NULL;
    return is_control(panes) ? place(panes) : (rect){ 0 };
}

int covered(void *ctl, double x, double y) { // later siblings are drawn on top
    for (char *c = ctl; is_control(c); c = parent(c))
        for (char *s = sibling(c); is_control(s); s = sibling(s)) {
            rect r = place(s);
            if (x >= r.l && x < r.r && y >= r.t && y < r.b) return 1;
        }
    return 0;
}

void *host_completions(void *win) {
    char *root = AT(char *, win, AT_WINDOW_ROOT);
    for (char *c = is_control(root) ? child(root) : NULL; is_control(c); c = sibling(c)) {
        char *in = child(c);
        if (is_control(in) && is_a(in, RVA_COMPLETIONS_VT)) return in;
    }
    return NULL;
}
const char *host_completion(void *list, size_t *len) {
    char *source = AT(char *, list, AT_COMPLETIONS_SOURCE), *handler = AT(char *, list, AT_COMPLETIONS_HANDLER);
    if (!source || !handler) return NULL;
    int row = AT(int, source, AT_SOURCE_CHOSEN);
    int (*order)[2] = AT(void *, source, AT_SOURCE_ORDER);
    char *entries = AT(char *, handler, AT_HANDLER_ENTRIES);
    if (!order || !entries || row < 0 || row >= AT(int, source, AT_SOURCE_COUNT)) return NULL;
    char *from = AT(char *, entries + (size_t)order[row][1] * ENTRY_SIZE, AT_ENTRY_TEXT), *to = AT(char *, handler, AT_HANDLER_TEXTS_END);
    if (!from || from >= to) return NULL;
    *len = to - from;
    return from;
}

const char *host_row(void *row, size_t *len) {
    char *c = row, **t = &AT(char *, row, AT_ROW_TEXT);
    while (is_control(c) && !is_a(c, RVA_COMPLETIONS_VT)) c = parent(c);
    if (!is_control(c) || !t[0]) return NULL;
    *len = t[1] - t[0];
    return t[0];
}
void host_row_cut(void *row, size_t len) { char **t = &AT(char *, row, AT_ROW_TEXT); t[1] = t[0] + len; }
void *host_row_font(void *row, int i) {
    void **of = AT(void **, row, AT_ROW_FONTS + (i >= 0 && i < 192 && AT(uint64_t, row, AT_ROW_MATCHED + i / 64 * 8) >> i % 64 & 1) * 8);
    return of ? *of : NULL;
}

char *pane_box(void *pane) {
    char *all = AT(char *, pane, AT_PANE_BOXES);
    return is_control(all) ? child(all) : NULL;
}
void *box_sheet(void *box) { return box && is_a(box, RVA_SHEET_BOX_VT) ? AT(void *, box, AT_BOX_SHEET) : NULL; }
int is_sheet_text(void *ctl) { return ctl && is_a(ctl, RVA_SHEET_TEXT_VT); }
char *text_box(void *text) {
    char *view = parent(text), *box = view ? parent(view) : NULL;
    return box && is_a(box, RVA_SHEET_BOX_VT) ? box : NULL;
}
int sheet_has_name(void *sheet, const char *name) { // a short C++ string: twice the length, then the text
    unsigned char *s = &AT(unsigned char, sheet, AT_SHEET_NAME);
    size_t n = strlen(name);
    return n <= 22 && s[0] == n * 2 && !memcmp(s + 1, name, n);
}

int is_side_bar(void *box) {
    char *up = parent(box);
    return up && is_a(up, RVA_EDIT_WINDOW_VT) && AT(void *, up, AT_SIDE_BAR) == box;
}
int is_tab(void *ctl) { return is_a(ctl, RVA_TAB_VT); }
int is_tab_close(void *ctl) { return is_a(ctl, RVA_TAB_CLOSE_VT); }
int is_heading(void *ctl) { return is_a(ctl, RVA_HEADING_VT); }
int is_label(void *ctl) { // subclasses keep the label's draw method
    return is_control(ctl) && (*(uintptr_t **)ctl)[SLOT_CTL_DRAW] == base + RVA_LABEL_DRAW;
}

void *label_font(void *label) { return FN(void *(*)(void *), RVA_LABEL_FONT)((char *)label + AT_LABEL_FONT); }

uint32_t label_color(void *label) {
    float rgba[4];
    FN(void (*)(float *, uint32_t), RVA_THEME_COLOR)(rgba, AT(uint32_t, label, AT_LABEL_COLOR));
    return FN(uint32_t (*)(float *), RVA_PACK_COLOR)(rgba);
}
