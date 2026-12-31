// Sticky scroll: the lines that open the blocks one is in stay at the top of the text.
#pragma once
#include "sublime.h"

int sticky_event(void *win, event *e); // -1: not ours, else the result
int sticky_message(char *msg);         // on the socket thread; whether it was ours
int sticky_install(void);
