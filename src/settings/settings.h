// The Settings tab: what Sublime and the packages let the user set. The plugin (plugin/lib/settings.py) reads and saves it.
#pragma once
#include "sidebar.h"
#include "ui.h"

extern ui_state settings_ui;
void settings_shown(void); // the tab was opened: asks the plugin for them
int settings_message(char *msg); // called on the socket thread; returns whether it was for us

void settings_draw(sidebar *s, void *ctx, double width, double height);
void settings_click(void *win, double x, double y, mouse_event m);
void settings_wheel(event *e);
int settings_key(event *e); // like search_key
void settings_focus(void);  // the search box
int settings_has_focus(void);
int settings_blur(void);    // returns whether it had focus
