// What was typed into a text field before.
#pragma once
enum { MAX_KEPT = 50 };
typedef struct { char *s[MAX_KEPT]; int n, at, browsing; char draft[256]; } history;

void history_keep(history *h, const char *now);
void history_leave(history *h);                             // the text was edited
const char *history_move(history *h, const char *now, int dir); // -1: older; NULL if there is no more
