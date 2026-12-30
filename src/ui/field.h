// A text field of one line.
#pragma once
#include "ui.h"

enum { BOX_H = 26 };
typedef struct {
    char s[256]; int len, caret, anchor; // selection: anchor to caret
    double x; int from; void *font;      // where the text was drawn, and its first character shown
} field;

void field_set(field *f, const char *s);
int field_insert(field *f, const char *s, int n); // over the selection; 0: no room
void field_select_all(field *f);
static inline int sel_from(field *f) { return f->anchor < f->caret ? f->anchor : f->caret; }
static inline int sel_to(field *f) { return f->anchor > f->caret ? f->anchor : f->caret; }

// -1: not for a field, 0: a character, wait for its EV_TEXT, 1: done. edited: called when
// the text changed, for a paste some time later.
int field_key(field *f, event *e, void (*edited)(field *));

void field_draw(void *ctx, const skin *k, field *f, rect r, double reserve, const char *hint, int focused, int id); // reserve: room for buttons
void field_press(field *f, double x, int extend); // starts selecting with the mouse
int field_drag(double x);  // returns whether anything changed
void field_release(void);
