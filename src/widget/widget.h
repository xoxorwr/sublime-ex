// The find and replace box at the top right of a view. Each view has its own.
//   widget.c        state, keys and mouse, messages
//   widget_draw.c   what it looks like
// The plugin finds and replaces (plugin/lib/finder.py); this only asks for it.
#pragma once
#include "field.h"

enum { W_QUERY, W_REPLACE };
enum { W_CASE = 1, W_WORD = 2, W_REGEX = 4, W_KEEP_CASE = 8, W_WITHIN = 16 }; // WITHIN: only in the selection
enum { A_FIELDS = 0, A_OPTION = 10, A_EXPAND = 50, A_PREVIOUS, A_NEXT, A_CLOSE, A_REPLACE_ONE, A_REPLACE_EACH, A_NONE };

typedef struct {
    void *sheet, *win;
    int id;            // of the view, for the plugin
    int open, focus;   // focus: a field, or -1
    field f[2];
    int options, replacing;
    int total, at;     // matches, and which one is selected, from 1; 0 if none
    double drop;       // moved down by this, off the match
    rect r;            // in the box of the sheet
    ui_state ui;
} widget;

int widget_event(void *win, event *e);  // -1: not ours, else the result
int widget_message(char *msg);          // on the socket thread; whether it was ours
int widget_install(void);

// widget_draw.c
void widget_place(widget *w, double left, double right); // the room there is; sets w->r
void widget_draw(widget *w, void *ctx, char *box, int focused);
