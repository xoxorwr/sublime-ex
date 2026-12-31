// Panels with code: what the chosen completion is, attached to Sublime's list, and help with the parameters of a call.
// The plugin says what is in them (plugin/lib/complete.py, plugin/lib/parameters.py).
#pragma once
#include "sublime.h"

int code_install(void); // 0 if done
void code_draw(void *win, void *ctx);  // over everything
int code_event(void *win, event *e);   // -1: not ours, else the result
int code_message(char *msg);           // on the socket thread; whether it was ours
