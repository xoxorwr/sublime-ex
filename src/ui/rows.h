// Rows of a side bar tab that scrolls: the Run and the Problems tab.
#pragma once
#include "sidebar.h"
#include "ui.h"

enum { ROW_PAD = 10, BASE = 22, STEP = 16, NAME = 18 }; // icons at BASE and STEP more for each level, names NAME after them
typedef struct { double scroll, content, shown; } scroller; // pixels
typedef struct { void *ctx; sidebar *s; double y, top, end, width; } list; // y: where the next row goes
list rows_begin(sidebar *s, void *ctx, scroller *at, double top, double width, double height);
void rows_end(list *l, scroller *at);
void rows_wheel(scroller *at, event *e);

typedef struct { rect r; double ty, right; int seen, hot; } row; // right: where its text has to end
row row_next(list *l, int id, int selected, const char *tip);
void row_guides(list *l, const row *w, double x); // under what a row at x is part of
void row_icon(list *l, const row *w, int id, double x, uint32_t c);
double row_text(list *l, const row *w, const char *s, double x, uint32_t c); // returns where it ends
void row_end(list *l, row *w, const char *s, uint32_t c); // at the right
void row_button(list *l, row *w, int icon_id, int id, const char *tip);
char *row_wrap(list *l, const char **s, double room); // the next words of s that fit, NULL at its end
void row_note(list *l, const char *s, uint32_t c); // as many rows as it needs
const char *row_file(const char *path); // without its folders
