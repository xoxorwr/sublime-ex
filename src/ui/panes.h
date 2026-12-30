// Where each editor pane is on screen, learned as panes draw.
#pragma once
#include "sublime.h"

typedef struct { void *win, *ctl, *grid; rect r; double tabs_h; } pane; // grid: holds all panes of the window
enum { MAX_PANES = 64 };
extern pane panes[MAX_PANES];
extern int npanes;

int pane_alive(const pane *p); // a closed pane stays listed until another is drawn there; check before using ctl
void panes_forget(void *win);
char *sheet_box(void *sheet, pane **where); // where it is shown; NULL if its tab is not in front
pane *pane_at(void *win, double x, double y);
int panes_install(void);
