// Small widgets for our panels: text fitting, clickable areas, hover, tooltips.
#pragma once
#include "arena.h"
#include "icons.h"
#include "palette.h"
#include "sublime.h"

void *ui_font(char *editor); // from window_editor: the font of labels
double ui_width(void *font, const char *s);
double ui_span(void *font, const char *s, int n); // width of the first n bytes
void ui_center(void *ctx, void *font, const char *s, rect r, uint32_t c);
char *ui_shorten(void *font, const char *s, double w); // with an ellipsis; in scratch
void ui_fit(void *font, const char *s, double w, char *out); // same, into out, which has 4 bytes more than s

// Areas are registered while drawing; the latest one is on top. Each panel has its own set.
enum { UI_AREAS = 256 };
typedef struct {
    struct { rect r; int id; const char *tip; } areas[UI_AREAS];
    int n, hot;            // hot: area under the mouse, or -1
    double mx, my, since;  // mouse
    void (*repaint)(void);
} ui_state;
void ui_begin(ui_state *u); // what is drawn from here on belongs to it
void ui_area(rect r, int id, const char *tip);
int ui_at(ui_state *u, double x, double y);   // area id or -1
int ui_hot(rect r);              // is the mouse over it
int ui_move(ui_state *u, double x, double y); // returns whether another area is under the mouse
void ui_press(ui_state *u);             // hides the tooltip
void ui_tooltip(void *ctx, const skin *k, double width, double height); // draw last

enum { UI_ON = 1, UI_DISABLED = 2 };
void ui_button(void *ctx, const skin *k, rect r, int icon_id, int id, const char *tip, int flags);
void ui_toggle(void *ctx, const skin *k, rect r, const char *label, int id, const char *tip, int on);
void ui_word_mark(void *ctx, const skin *k, rect r, int on); // tells "whole word" from plain letters
