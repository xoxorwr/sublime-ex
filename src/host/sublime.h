// Interface to Sublime Text: its windows, controls, text and drawing.
// The addresses behind it are in one header per platform and build.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double l, t, r, b; } rect;
static inline int inside(rect r, double x, double y) { return x >= r.l && x < r.r && y >= r.t && y < r.b; }

// Input. Sublime's own events; read them with the functions below.
typedef struct event event;
enum { EV_KEY = 0, EV_TEXT = 1, EV_BUTTON = 2, EV_MOTION = 3, EV_WHEEL = 6, EV_CLOSED = 9 }; // EV_CLOSED: window is gone
enum {
    K_BACKSPACE = 0x80000008, K_TAB = 0x80000009, K_ENTER = 0x8000000d, K_ESCAPE = 0x8000001b,
    K_DELETE = 0x8000007f, K_UP = 0x80000111, K_DOWN, K_RIGHT, K_LEFT, K_HOME = 0x80000116, K_END,
    K_PAGE_UP = 0x80000118, K_PAGE_DOWN, K_F1, K_INSERT = 0x80000115, K_SPACE = 0x80000020,
    K_PAD = 0x80000100, K_PAD_ENTER = 0x8000010f, // number pad, from its 0
    K_MODIFIERS = 0x8000012c, // these and up: shift, ctrl, locks...
    K_CTRL = 0x80000136, // either one
    M_SHIFT = 0x20, M_CTRL = 0x40, M_ALT = 0x80, M_SUPER = 0x100,
};
enum { B_LEFT = 1, B_RIGHT, B_MIDDLE };
typedef struct { double x, y; int button, pressed; uint32_t mods; } mouse_event;
typedef struct { uint32_t text, key, mods; int pressed; } key_event; // text: the character, for EV_TEXT
int event_type(const event *e);
mouse_event event_mouse(const event *e);
key_event event_key(const event *e);
extern uint32_t mods_held; // as of the last key or click
double event_wheel(const event *e); // lines, positive is down
int event_pass(void *win, event *e); // let Sublime handle it
int event_pass_at(void *win, event *e, double x, double y); // as if it happened there
void event_fake_motion(void *win, double x, double y);

// Hooks. Each control hook calls the function it gets back in *orig.
typedef struct {
    void (*draw)(void *win, void *ctx); // after Sublime drew the window
    int (*event)(void *win, event *e);  // returns whether it was handled
} window_hooks;
typedef void ctl_draw_fn(void *ctl, void *ctx, void *rects, int n, rect area); // area: what is asked for, in the control
typedef void ctl_layout_fn(void *ctl);
int host_attach(void); // 0: not a Sublime Text we know
int host_hook_windows(window_hooks h); // these return 0 if done
int host_hook_panes(ctl_draw_fn *draw, ctl_draw_fn **orig);
int host_hook_boxes(ctl_draw_fn *draw, ctl_draw_fn **orig, ctl_layout_fn *layout, ctl_layout_fn **orig_layout); // the side bar is one
int host_hook_editor(ctl_draw_fn *draw, ctl_draw_fn **orig, ctl_layout_fn *layout, ctl_layout_fn **orig_layout); // what fills a window
int host_hook_sheets(ctl_layout_fn *box, ctl_layout_fn **orig_box, ctl_draw_fn *text, ctl_draw_fn **orig_text);
int host_hook_thumbs(ctl_draw_fn *draw, ctl_draw_fn **orig); // of scroll bars
int host_hook_sheet_draw(ctl_draw_fn *draw, ctl_draw_fn **orig); // over the text of a sheet; draw is for its box
int host_on_sheet_gone(void (*fn)(void *sheet)); // up to three; it is being freed
int host_hook_text_over(ctl_draw_fn *draw, ctl_draw_fn **orig); // over the text and the carets of a sheet
void text_draw_at(void *ctl, void *ctx, rect to, double y); // the text at y once more, somewhere else
extern void *cur_win; // window being drawn

// Drawing. Colors are RGBA with red in the low byte.
typedef struct { float w, h; } run; // glyph run made by Sublime's shaper; more follows
void fill(void *ctx, rect r, uint32_t rgba);
uint32_t theme_fill(void *box); // what the theme fills a side bar with; 0 if nothing
extern uint32_t last_fill; // color of the latest rectangle drawn, ours or Sublime's
uint32_t with_alpha(uint32_t c, double a);
enum { FONT_BOLD = 1, FONT_ITALIC = 2 };
void *font_load(const char *face, double size, int style); // Sublime keeps it
run *shape(void *font, const char *str);
void text(void *ctx, void *font, const char *str, double x, double y, uint32_t rgba);
int ctx_transform(void *ctx, double out[4]); // x, y, scale x, scale y
const char *ctx_name(void *ctx);
enum { CURSOR_OWN, CURSOR_ROW_RESIZE, CURSOR_COL_RESIZE, CURSOR_ARROW, CURSOR_TEXT };
void host_cursor(void *win, int cursor); // OWN: the one Sublime had set
int window_has_focus(void *win);
void repaint(void *win);
void repaint_area(void *win, rect r); // in the window

// Controls
rect *bounds(void *ctl);
char *parent(void *ctl);
char *child(void *ctl); // the first one
char *last_child(void *ctl);
char *sibling(void *ctl); // the next one
int is_control(void *c);
void set_bounds(void *ctl, rect r);
void mark_layout(void *ctl);
char *window_editor(void *ctl);    // the control that fills the window this one is in
char *editor_panes(void *editor); // the control that holds all panes
rect host_room(void *win);        // where they are in the window
void *host_focus(void *win);      // the control that gets the keys
void focus_take(void *win);       // from the file, for a part of ours: to the status bar, which has no use for it
int focus_is_ours(void *win);     // whether it is still there
void focus_return(void *win);     // to the file that had it last
char *pane_tabs(void *pane);
rect place(void *ctl); // in the window
int covered(void *ctl, double x, double y); // is something else on top there (in the window)
int side_bar_shown(void *win);    // Sublime also hides one with nothing in it
int is_side_bar(void *box);
int is_tab(void *ctl);
int is_tab_close(void *ctl);
// A sheet is what a tab shows. It has a box on screen while its tab is in front.
char *pane_box(void *pane);  // the first box; siblings follow if several tabs are selected
void *box_sheet(void *box);  // NULL if it is not text, or there is no box
char *text_box(void *text);  // from the control that draws the text
int is_sheet_text(void *ctl);
int sheet_has_name(void *sheet, const char *name); // up to 22 bytes
int is_label(void *ctl); // check before the two below: other controls hold garbage there
int is_heading(void *ctl); // a label too
void *label_font(void *label);
uint32_t label_color(void *label);

// The completion list that is open in a window, or NULL.
void *host_completions(void *win);
const char *host_completion(void *list, size_t *len); // what the chosen entry inserts, or its command; NULL if there is none
int host_hook_rows(ctl_draw_fn *draw, ctl_draw_fn **orig);
const char *host_row(void *row, size_t *len); // the text of one of its rows, NULL if it is in another list. Without a zero byte
void host_row_cut(void *row, size_t len);     // to draw only so much of it, for a while
void *host_row_font(void *row, int i);        // of its character i, -1: of what does not match. NULL before the first drawing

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
