#include "history.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void history_keep(history *h, const char *now) {
    int k = 0;
    if (!*now || (h->browsing && !strcmp(now, h->s[h->at]))) return;
    while (k < h->n && strcmp(h->s[k], now)) k++;
    if (k == h->n && h->n < MAX_KEPT) h->n++;
    else { // move it to the end, or make room
        if (k == h->n) k = 0;
        free(h->s[k]);
        memmove(h->s + k, h->s + k + 1, (h->n - k - 1) * sizeof *h->s);
    }
    h->s[h->n - 1] = strdup(now);
    h->browsing = 0;
}

void history_leave(history *h) { h->browsing = 0; }

const char *history_move(history *h, const char *now, int dir) {
    int at = h->browsing ? h->at : h->n;
    if (!h->browsing) {
        if (dir > 0) return NULL;
        snprintf(h->draft, sizeof h->draft, "%s", now);
    }
    do at += dir; while (at >= 0 && at < h->n && !strcmp(h->s[at], now));
    if (at < 0) return NULL;
    h->at = at;
    h->browsing = at < h->n;
    return h->browsing ? h->s[at] : h->draft;
}
