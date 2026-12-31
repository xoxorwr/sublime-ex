// What was typed into a text field before.
#pragma once
enum { MAX_KEPT = 50, MAX_TEXT = 256 }; // of a field
typedef struct { char s[MAX_KEPT][MAX_TEXT]; int n, at, browsing; char draft[MAX_TEXT]; } history;

void history_keep(history *h, const char *now);
void history_leave(history *h);                             // the text was edited
const char *history_move(history *h, const char *now, int dir); // -1: older; NULL if there is no more
