// Tab strip above the native side bar, and the space below it.
#pragma once
#include "palette.h"
#include "sublime.h"

enum { STRIP_H = 34, MODE_FILES = 0, MODE_SEARCH = 1 };
typedef struct {
    char *box, *win;
    union { skin k; struct { void *font; palette c; }; }; // font of tree entries
    void *bold;        // and of headings
    uint32_t bg, heading, entry; // as painted by the theme
    int mode, hover;   // hover is a tab index + 1
    double tab_w[2];
} sidebar;

int sidebar_event(void *win, event *e); // -1: not ours, else the result
skin ui_skin(void *win, char *editor); // font and colors for all our parts: those of the side bar
void sidebar_show_mode(void *win, int mode);
void sidebar_repaint_all(void);
int sidebar_install(void);
