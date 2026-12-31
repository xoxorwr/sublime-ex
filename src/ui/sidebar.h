// Tab strip above the native side bar, and the space below it.
#pragma once
#include "palette.h"
#include "sublime.h"

enum { STRIP_H = 34, ROW_H = 22, MODE_FILES = 0, MODE_SEARCH = 1, MODE_RUN = 2, MODE_PROBLEMS = 3, MODE_SETTINGS = 4, MODE_REFERENCES = 5, MODES };
typedef struct {
    char *box, *win;
    union { skin k; struct { void *font; palette c; }; }; // font of tree entries
    void *bold;        // and of headings
    uint32_t bg, heading, entry; // as painted by the theme
    int mode, before, hover; // before: References; hover is a tab index + 1
    double tab_w, count_w, tabs_w; // each, what the count of Problems adds, and all but Settings, which is at the right edge
} sidebar;

int sidebar_event(void *win, event *e); // -1: not ours, else the result
void sidebar_draw_tip(void *win, void *ctx); // the name of the tab under the mouse, over everything else
skin ui_skin(void *win, char *editor); // font and colors for all our parts: those of the side bar
void sidebar_show_mode(void *win, int mode);
void sidebar_leave_mode(void *win, int mode); // to the one before, if it shows this
void sidebar_repaint_all(void);
int sidebar_has_focus(void); // do keys go to a field of ours
int sidebar_blur(void);      // returns whether they did
int sidebar_install(void);
