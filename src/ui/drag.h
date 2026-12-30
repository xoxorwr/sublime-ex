// Drag a tab onto a pane to split it, with a preview of the result.
#pragma once
#include "sublime.h"

void drag_draw(void *win, void *ctx);
int drag_event(void *win, event *e);
