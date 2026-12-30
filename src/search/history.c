#include "history.h"
#include "search.h"

enum { MAX_KEPT = 50 };
static struct { char *s[MAX_KEPT]; int n, at, browsing; char draft[256]; } past[NFIELDS];

void history_keep(void) {
    for (int i = 0; i < NFIELDS; i++) {
        const char *now = find.f[i].s;
        int n = past[i].n, k = 0;
        if (!*now || (past[i].browsing && !strcmp(now, past[i].s[past[i].at]))) continue;
        while (k < n && strcmp(past[i].s[k], now)) k++;
        if (k == n && n < MAX_KEPT) past[i].n = ++n;
        else { // move it to the end, or make room
            if (k == n) k = 0;
            free(past[i].s[k]);
            memmove(past[i].s + k, past[i].s + k + 1, (n - k - 1) * sizeof(char *));
        }
        past[i].s[n - 1] = strdup(now);
        past[i].browsing = 0;
    }
}

void history_leave(int i) { past[i].browsing = 0; }

int history_move(int i, int dir) {
    const char *now = find.f[i].s;
    int at = past[i].browsing ? past[i].at : past[i].n;
    if (!past[i].browsing) {
        if (dir > 0) return 0;
        strcpy(past[i].draft, now);
    }
    do at += dir; while (at >= 0 && at < past[i].n && !strcmp(past[i].s[at], now));
    if (at < 0) return 0;
    past[i].at = at;
    past[i].browsing = at < past[i].n;
    field_set(&find.f[i], past[i].browsing ? past[i].s[at] : past[i].draft);
    return 1;
}
