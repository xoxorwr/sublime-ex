#include "results.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void results_free(results *r) {
    arena_free(&r->mem);
    *r = (results){ 0 };
}

char *snippet(arena *a, const char *raw, int len, int start, int *at) {
    int cut = strspn(raw, " \t\r\f\v"), far;
    if (cut > start) cut = start;
    if ((far = start - cut > 30))
        for (cut = start - 20; cut < start && (raw[cut] & 0xc0) == 0x80;) cut++;
    int n = len - cut;
    if (n > 200) for (n = 200; n && (raw[cut + n] & 0xc0) == 0x80;) n--;
    char *s = arena_text(a, "%s%.*s", far ? "…" : "", n, raw + cut);
    for (unsigned char *c = (unsigned char *)s; *c; c++) { // control characters
        if (*c < 0x20 || *c == 0x7f) *c = ' ';
        else if (*c == 0xc2 && c[1] >= 0x80 && c[1] < 0xa0) c[0] = c[1] = ' ';
    }
    *at = start - cut + (far ? (int)strlen("…") : 0);
    return s;
}

void results_line(results *r, const char *path, int number, const char *text) {
    if (!r->nfiles || strcmp(r->files[r->nfiles - 1].path, path)) {
        char *name = arena_copy(&r->mem, path, strlen(path));
        arena_add(&r->mem, r->files, r->nfiles) = (file){ .path = name, .first = r->nhits };
    }
    char *copy = arena_copy(&r->mem, text, strlen(text));
    arena_add(&r->mem, r->lines, r->nlines) = (source_line){ copy, number };
}

hit *results_hit(results *r, int from, int to, int col, int cut, const char *with) {
    const source_line *l = &r->lines[r->nlines - 1];
    hit h = { .file = r->nfiles - 1, .src = r->nlines - 1, .line = l->number, .from = from, .to = to, .col = col, .cut = cut };
    h.text = snippet(&r->mem, l->text, strlen(l->text), from, &h.start);
    int size = strlen(h.text);
    h.len = to - from > size - h.start ? size - h.start : to - from;
    h.with = with ? arena_copy(&r->mem, with, strlen(with)) : NULL;
    r->files[h.file].count++;
    r->files[h.file].left++;
    hit *added = &arena_add(&r->mem, r->hits, r->nhits);
    *added = h;
    return added;
}
