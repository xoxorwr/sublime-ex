// Where each editor pane is on screen, learned as panes draw.
#pragma once
#include "sublime.h"

typedef struct { void *win, *ctl; rect r; double tabs_h; } pane;
enum { MAX_PANES = 64 };
extern pane panes[MAX_PANES];
extern int npanes;

pane *pane_at(void *win, double x, double y);
int panes_install(void);
