// The Problems tab: what compilers complain about, in the Run tab's builds.
//   read.c          finds it in their output
//   problems.c      the list of each window: what goes in it, and when it starts over
//   problems_view.c the tab
#pragma once
#include "arena.h"
#include "read.h"
#include "rows.h"
#include "term.h"

enum { MAX_PROBLEMS = 500 };
typedef struct { const char *path, *text; int line, col, kind, file; } problem; // notes follow what they are about; line: 0 if it is only a text
typedef struct { const char *path; int n, folded; } problem_file; // n: without the notes

typedef struct board {
    struct board *next;
    void *win;                      // NULL once it is closed; then free for another one
    arena mem;                      // of the list; emptied when it starts over
    problem *all; int n;
    problem_file *files; int nfiles;
    int errors, warnings;
    int chosen, reveal;             // chosen: -1 if none; reveal: scroll to it
    int building;                   // builds that go on
    int untold;                     // the plugin does not have this list yet
    ui_state ui;
    scroller at;
} board;

board *problems_in(void *win);  // made when first asked for
void problems_closed(void *win);
int problems_any(void *win);
void problems_go(board *b, int i); // shows it in the editor
int problems_message(char *msg);   // on the socket thread; whether it was ours

// Builds. The list of one replaces that of the last one, unless both run at the same time.
void problems_build(term *t, void *win, const char *dir); // what comes next is from a build that starts in dir
void problems_built(term *t);   // and this was all, or t is closed
void problems_output(term *t, const char *s, size_t n);

// problems_view.c
void problems_draw(sidebar *s, void *ctx, double width, double height);
void problems_click(void *win, double x, double y, mouse_event m);
