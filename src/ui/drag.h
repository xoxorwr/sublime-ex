// Drag a tab onto a pane to split it, with a preview of the result.
#pragma once
#include "palette.h"
#include "sublime.h"

enum { ZONE_NONE, ZONE_CENTER, ZONE_LEFT, ZONE_RIGHT, ZONE_TOP, ZONE_BOTTOM, ZONE_EXTRA };
int drag_zone(rect r, double x, double y, rect *out); // the outer quarter splits; out: what the tab would get

void drag_draw(void *win, void *ctx);
int drag_event(void *win, event *e);
int drag_busy(void); // a tab is pressed or dragged

// One more place to drop a tab of Sublime's, besides its panes.
typedef struct {
    int (*over)(void *win, void *pane, double x, double y, rect *out); // is this it, for the tab in front in that pane
    void (*drop)(void *win, void *pane);
} drag_place;
extern drag_place drag_extra;

// Something of our own that can become a tab.
void drag_carry(void *win, double x, double y, skin k, const char *label, const rect *aim); // it is being dragged here; aim: over a place of our own
int drag_land(char *where, size_t size); // ends that; whether it was over a pane: "side x y"
