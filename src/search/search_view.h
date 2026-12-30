// Shared by the files that draw the search panel.
#pragma once
#include "search.h"
#include "ui.h"

enum { PAD = 10, INDENT = 24, BOX_H = 26 };
enum { A_FIELD = 0, A_OPT = 10, A_REFRESH = 20, A_CLEAR, A_TREE, A_COLLAPSE, A_DETAILS, A_REPLACING, A_REPLACE_ALL, A_EDITOR,
       A_UNDO, A_UNDO_FORGET,
       A_ROW_REPLACE, A_ROW_DISMISS, A_ROW = 1000 };

// search_fields.c
void field_draw(void *ctx, sidebar *s, int i, rect r, double reserve, const char *hint);
void field_press(int i, double x, int extend);

// search_rows.c
extern int action_row; // the row whose buttons are showing
void rows_draw(void *ctx, sidebar *s, double y, double width, double height);
