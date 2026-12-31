// Line icons drawn as shapes, so they look the same with any font.
#pragma once
#include <stdint.h>

enum { ICON_REFRESH, ICON_CLEAR, ICON_TREE, ICON_LIST, ICON_COLLAPSE, ICON_EXPAND, ICON_MORE, ICON_REPLACE,
       ICON_REPLACE_ALL, ICON_CLOSE, ICON_BOOK, ICON_GEAR, ICON_RIGHT, ICON_DOWN, ICON_PLUS,
       ICON_ARROW_UP, ICON_ARROW_DOWN, ICON_SELECTION,
       ICON_FILE, ICON_SOURCE, ICON_MARKUP, ICON_CSS, ICON_TEXT,
       ICON_PLAY, ICON_BUG, ICON_CONTINUE, ICON_PAUSE, ICON_OVER, ICON_INTO, ICON_OUT, ICON_RESTART, ICON_STOP,
       ICON_DOT, ICON_RING, ICON_EDIT, NICONS };
enum { ICON_SIZE = 16 };

void icon(void *ctx, int id, double x, double y, uint32_t c); // top left corner
