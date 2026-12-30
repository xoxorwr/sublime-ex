// Interface to Sublime Text: its windows, controls, text and drawing.
// The addresses behind it are in one header per platform and build.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double l, t, r, b; } rect;

// Input. Sublime's own events; read them with the functions below.
typedef struct event event;
enum { EV_KEY = 0, EV_TEXT = 1, EV_BUTTON = 2, EV_MOTION = 3, EV_WHEEL = 6, EV_CLOSED = 9 }; // EV_CLOSED: window is gone
enum {
    K_BACKSPACE = 0x80000008, K_TAB = 0x80000009, K_ENTER = 0x8000000d, K_ESCAPE = 0x8000001b,
    K_DELETE = 0x8000007f, K_UP = 0x80000111, K_DOWN, K_RIGHT, K_LEFT, K_HOME = 0x80000116, K_END,
    K_PAGE_UP = 0x80000118, K_PAGE_DOWN,
    M_SHIFT = 0x20, M_CTRL = 0x40, M_ALT = 0x80,
};
typedef struct { double x, y; int button, pressed; uint32_t mods; } mouse_event;
typedef struct { uint32_t text, key, mods; int pressed; } key_event; // text: the character, for EV_TEXT
int event_type(const event *e);
mouse_event event_mouse(const event *e);
key_event event_key(const event *e);
double event_wheel(const event *e); // lines, positive is down
int event_pass(void *win, event *e); // let Sublime handle it
int event_pass_at(void *win, event *e, double x, double y); // as if it happened there
void event_fake_motion(void *win, double x, double y);

// Hooks. Each control hook calls the function it gets back in *orig.
typedef struct {
    void (*draw)(void *win, void *ctx); // after Sublime drew the window
    int (*event)(void *win, event *e);  // returns whether it was handled
} window_hooks;
typedef void ctl_draw_fn(void *ctl, void *ctx);
typedef void ctl_layout_fn(void *ctl);
int host_attach(void); // 0: not a Sublime Text we know
int host_hook_windows(window_hooks h); // these return 0 if done
int host_hook_panes(ctl_draw_fn *draw, ctl_draw_fn **orig);
int host_hook_boxes(ctl_draw_fn *draw, ctl_draw_fn **orig, ctl_layout_fn *layout, ctl_layout_fn **orig_layout); // the side bar is one
extern void *cur_win; // window being drawn

// Drawing. Colors are RGBA with red in the low byte.
typedef struct { float w, h; } run; // glyph run made by Sublime's shaper; more follows
void fill(void *ctx, rect r, uint32_t rgba);
extern uint32_t last_fill; // color of the latest rectangle drawn, ours or Sublime's
uint32_t with_alpha(uint32_t c, double a);
run *shape(void *font, const char *str);
void text(void *ctx, void *font, const char *str, double x, double y, uint32_t rgba);
int ctx_transform(void *ctx, double out[4]); // x, y, scale x, scale y
const char *ctx_name(void *ctx);
void repaint(void *win);

// Controls
rect *bounds(void *ctl);
char *parent(void *ctl);
char *child(void *ctl); // the first one
char *last_child(void *ctl);
char *sibling(void *ctl); // the next one
int is_control(void *c);
void set_bounds(void *ctl, rect r);
void mark_layout(void *ctl);
char *pane_tabs(void *pane);
int is_side_bar(void *box);
int is_tab(void *ctl);
int is_tab_close(void *ctl);
int is_label(void *ctl); // check before the two below: other controls hold garbage there
int is_heading(void *ctl); // a label too
void *label_font(void *label);
uint32_t label_color(void *label);

// Search: Sublime's own Find in Files. All on the main thread; the callbacks come later.
typedef struct { const char *path, *text; } unsaved_file;
typedef struct {
    const char *query, *replace; // replace: to fill in found_match.with, or NULL
    int regex, match_case, word, gitignore;
    char **folders, **files; int nfolders, nfiles;
    // Patterns: * also matches /, one without / is a file name, one that does not start with / fits at any depth.
    char **include, **exclude, **skip_folders; int ninclude, nexclude, nskip_folders;
    unsaved_file *unsaved; int nunsaved;
} search_query;
typedef struct { int from, to, col, cut; char *with; } found_match; // bytes in the line; cut: goes on past it
typedef struct { const char *path; int number; const char *text; found_match *matches; int nmatches; } found_line;
typedef struct {
    int (*found)(void *data, const found_line *l);                // 0: enough
    void (*done)(void *data, const char *problem, int stopped); // last call; stopped: there may be more
} search_calls;
typedef struct search_job search_job;
search_job *host_search(const search_query *q, search_calls calls, void *data);
void host_search_cancel(search_job *s); // no more calls, not even done
