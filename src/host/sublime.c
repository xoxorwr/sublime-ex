// Calls into Sublime Text, and hooks in its vtables.
#include "build.h"
#include "os.h"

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
    { RVA_BOX_VT, 0, RVA_CONTROL_SLOT0 }, { RVA_HEADING_VT, 0, RVA_CONTROL_SLOT0 },
    { RVA_TAB_VT, 0, RVA_CONTROL_SLOT0 }, { RVA_TAB_CLOSE_VT, 0, RVA_CONTROL_SLOT0 },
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

static void on_draw(void *win, void *ctx, void *rects, int n, rect area) {
    void *prev = cur_win;
    cur_win = win;
    orig_draw(win, ctx, rects, n, area);
    if (ctx) hooks.draw(win, ctx);
    cur_win = prev;
}
static void on_draw2(void *w, void *ctx, void *rects, int n, rect area) { on_draw((char *)w - AT_WINDOW_VT2, ctx, rects, n, area); }
static int on_event(void *win, event *e) { return hooks.event(win, e); }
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

int event_type(const event *e) { return e->type; }
mouse_event event_mouse(const event *e) {
    return (mouse_event){ e->mouse.x, e->mouse.y, e->mouse.button, e->mouse.pressed, e->mouse.mods };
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

void fill(void *ctx, rect r, uint32_t c) {
    paint p = { .color = { c, c >> 8, c >> 16, c >> 24 } };
    (*(fill_fn ***)ctx)[SLOT_FILL](ctx, r, p);
}

uint32_t with_alpha(uint32_t c, double a) {
    return (c & 0xffffff) | (uint32_t)((c >> 24) * a) << 24;
}

static struct { void *font; char *str; run *r; } runs[1024];

run *shape(void *font, const char *str) {
    typedef run *shape_fn(void *, const char *, size_t);
    uint32_t h = 2166136261u ^ (uint32_t)((uintptr_t)font >> 4);
    for (const char *c = str; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    int i = h % 1024;
    if (runs[i].r && runs[i].font == font && !strcmp(runs[i].str, str)) return runs[i].r;
    if (runs[i].r) FN(void (*)(void *), RVA_FREE)(runs[i].r);
    free(runs[i].str);
    void *shaper = AT(void *, font, AT_FONT_SHAPER);
    runs[i].font = font;
    runs[i].str = strdup(str);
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

void repaint(void *win) {
    void *platform = AT(void *, win, AT_WINDOW_PLATFORM);
    void *native = platform ? AT(void *, platform, AT_PLATFORM_NATIVE) : NULL;
    if (native) os_redraw(native);
}

rect *bounds(void *ctl) { return &AT(rect, ctl, AT_BOUNDS); }
char *parent(void *ctl) { return AT(char *, ctl, AT_PARENT); }
char *child(void *ctl) { return AT(char *, ctl, AT_CHILD); }
char *last_child(void *ctl) { return AT(char *, ctl, AT_LAST_CHILD); }
char *sibling(void *ctl) { return AT(char *, ctl, AT_SIBLING); }
int is_control(void *c) { return c && **(uintptr_t **)c == base + RVA_CONTROL_SLOT0; }
void set_bounds(void *ctl, rect r) { FN(void (*)(void *, rect), RVA_SET_BOUNDS)(ctl, r); }
void mark_layout(void *ctl) { FN(void (*)(void *), RVA_MARK_LAYOUT)(ctl); }

char *pane_tabs(void *pane) { return AT(char *, pane, AT_PANE_TABS); }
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
