// Terminals, in a panel below the editor or in tabs of it.
//   term.c        one terminal: Ghostty's emulator and a shell
//   term_input.c  keys, mouse, selection
//   term_draw.c   draws the grid, with every character in its own cell
//   glyphs.c      lines and blocks, drawn to fill their cell
//   links.c       finds and opens the path or address under the mouse
//   view.c        one on screen: grid, scrollbar and input
//   tab.c         those in Sublime's own tabs
//   panel.c       the panel below the editor, and its tabs
#pragma once
#include "os.h"
#include "sublime.h"
#include <ghostty/vt.h>
#include <pthread.h>

typedef struct {
    uint32_t bg, fg, cursor, select, ansi[16];
    char face[128];
    double size;
    double cell_w, cell_h;
} term_look;
extern term_look look; // the same for all

typedef struct term term;
struct term {
    term *next;
    GhosttyTerminal vt;
    GhosttyRenderState frame;
    GhosttyRenderStateRowIterator rows;
    GhosttyRenderStateRowCells cells;
    GhosttyKeyEncoder keys; GhosttyKeyEvent key;
    GhosttyMouseEncoder mice; GhosttyMouseEvent mouse;
    GhosttySelectionGesture gesture;
    GhosttySelectionGestureEvent press, drag, release, tick;
    pty *shell;
    int cols, rows_n;
    int untold; // the shell does not know this size yet
    int hold;            // the program is in the middle of an update
    int selecting, buttons; // mouse buttons held down
    double mx, my, wheel; // latest position; part of a line scrolled
    uint32_t last_key;
    int hot, held; double grab; // see view.c
    char name[64]; int renamed; // program in front
    // For a program of the Run tab, which stays when it ends; NULL for a shell.
    void (*over)(void *owner, int gone); void *owner; // it ended, or the terminal is gone
    int keep; // lldb-dap clears the screen before it starts a program: leave that out
    int icon; uint32_t icon_color; // on its tab; 0: none
    void (*changed)(void *panel); // the panel or the tab that shows it now
    void *panel;
    pthread_mutex_t lock; pthread_cond_t taken; // guard the rest
    char *in; size_t in_len, in_cap; // output not shown yet
    int scheduled, ended, closed, told;
};

// term.c
term *term_new(const char *dir, int cols, int rows, void (*changed)(void *panel), void *panel);
// One for a program, that is not running yet: `over` hears of its end.
term *term_for(const char *name, void (*over)(void *owner, int gone), void *owner);
int term_run(term *t, char *const *argv, char *const *env, const char *dir); // when nothing runs in it; 0 if it did not start
void term_stop(term *t); // ends its program
void term_print(term *t, const char *s);
void term_close(term *t); // may be freed later
int term_ended(term *t);  // whether to close it
void term_resize(term *t, int cols, int rows);
void terms_restyle(void); // after `look` changed
void term_send(term *t, const char *s, size_t n);
int term_mode(term *t, GhosttyMode mode);
void term_scroll(term *t, int lines);
void term_scroll_to(term *t, size_t row);
void term_to_bottom(term *t);
GhosttyTerminalScrollbar term_scrollbar(term *t);

// term_input.c. Positions are relative to the grid.
int term_key(term *t, event *e); // like search_key
void term_paste_clipboard(term *t);
void term_unselect(term *t);
int term_copy(term *t); // whether there was a selection
void term_press(term *t, mouse_event m);
void term_release(term *t, mouse_event m);
void term_motion(term *t, mouse_event m);
void term_wheel(term *t, double lines, mouse_event m);
void term_focus(term *t, int on);
void term_let_go(term *t); // forget a selection being made

// links.c
typedef struct { int x0, y0, x1, y1; } span; // from one cell to another, both included
int term_link_at(term *t, int x, int y, span *at); // whether there is one
int term_open_link(term *t, int x, int y);

// term_draw.c
int look_set(const char *msg); // "bg fg cursor red green yellow blue magenta cyan em face", em: width of an m; 0 if malformed
void term_draw(term *t, void *ctx, rect r, int focused);

// glyphs.c
int glyph(void *ctx, uint32_t c, rect cell, uint32_t color); // 0: leave it to the font

// view.c
void view_fit(term *t, double w, double h);
void view_min(double *w, double *h); // the least it should get
void view_draw(term *t, void *ctx, rect r, int focused);
int view_key(term *t, event *e); // -1: for Sublime
void view_watch(event *e);  // every event goes here first: ctrl shows the link under the mouse, whoever has the keys
void view_forget(term *t);  // it is being closed
int view_mouse(term *t, event *e, rect r, double x, double y); // drawn at r; whether to draw it again

// tab.c
int tab_event(void *win, event *e); // like panel_event
int tab_open(void *win, term *t, const char *where); // moves it to a tab; 0 if that failed
int tab_in_front(void *pane_ctl);   // does this pane show a terminal
void tab_dock(void *win, void *pane_ctl); // moves that one to the panel
void tab_closed(int id);
int tab_install(void);

// panel.c
int panel_take(void *win, term *t, int docking); // docking: from a tab, which will be closed. 0: no room
int panel_show(void *win, term *t); // brings it to the front, or adds it; 0: no room
int panel_has_focus(void *win);
int panel_is_docking(void *win); // a tab is closing for it, which moves the focus
void panel_blur(void *win);
int panel_landing(void *win, double x, double y, rect *out); // would a terminal dropped here go to the panel
int panel_event(void *win, event *e); // -1: not ours, else the result
int panel_message(char *msg);         // on the socket thread; whether it was ours
int panel_install(void);
