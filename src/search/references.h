// The References tab: where a name is used, as a language server says, and renaming it. Each window has its own; it is
// there only while it holds something.
#pragma once
#include "sidebar.h"
#include "ui.h"

int references_any(void *win);
void references_closed(void *win); // the window
int references_message(char *msg); // called on the socket thread; returns whether it was for us

void references_draw(sidebar *s, void *ctx, double width, double height);
void references_click(void *win, double x, double y, mouse_event m);
void references_wheel(void *win, event *e);
int references_key(void *win, event *e); // like search_key
ui_state *references_ui(void *win);
void references_focus(void *win);
int references_has_focus(void);
int references_is_typing(void); // the new name
int references_blur(void);      // returns whether it had focus
