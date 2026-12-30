// Small widgets for our panels: text fitting, clickable areas, hover, tooltips.
#pragma once
#include "icons.h"
#include "sidebar.h"

double ui_width(void *font, const char *s);
double ui_span(void *font, const char *s, int n); // width of the first n bytes
void ui_center(void *ctx, void *font, const char *s, rect r, uint32_t c);
char *ui_shorten(void *font, const char *s, double w); // malloc'd, with an ellipsis

// Areas are registered while drawing; the latest one is on top.
void ui_begin(void);
void ui_area(rect r, int id, const char *tip);
int ui_at(double x, double y);   // area id or -1
int ui_hot(rect r);              // is the mouse over it
int ui_move(double x, double y); // returns whether another area is under the mouse
void ui_press(void);             // hides the tooltip
void ui_tooltip(void *ctx, sidebar *s, double width, double height); // draw last

enum { UI_ON = 1, UI_DISABLED = 2 };
void ui_button(void *ctx, sidebar *s, rect r, int icon_id, int id, const char *tip, int flags);
void ui_toggle(void *ctx, sidebar *s, rect r, const char *label, int id, const char *tip, int on);
