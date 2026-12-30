#define _GNU_SOURCE // asprintf
#include "results.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void results_free(results *r) {
    for (int i = 0; i < r->nfiles; i++) { free(r->files[i].path); free(r->files[i].rel); }
    for (int i = 0; i < r->nhits; i++) { free(r->hits[i].text); free(r->hits[i].with); }
    for (int i = 0; i < r->nlines; i++) free(r->lines[i].text);
    free(r->files); free(r->hits); free(r->lines);
    *r = (results){ 0 };
}

char *snippet(const char *raw, int len, int start, int *at) {
    int cut = strspn(raw, " \t\r\f\v"), far;
    if (cut > start) cut = start;
    if ((far = start - cut > 30))
        for (cut = start - 20; cut < start && (raw[cut] & 0xc0) == 0x80;) cut++;
    int n = len - cut;
    if (n > 200) for (n = 200; n && (raw[cut + n] & 0xc0) == 0x80;) n--;
    char *s;
    if (asprintf(&s, "%s%.*s", far ? "…" : "", n, raw + cut) < 0) abort();
    for (unsigned char *c = (unsigned char *)s; *c; c++) { // control characters
        if (*c < 0x20 || *c == 0x7f) *c = ' ';
        else if (*c == 0xc2 && c[1] >= 0x80 && c[1] < 0xa0) c[0] = c[1] = ' ';
    }
    *at = start - cut + (far ? (int)strlen("…") : 0);
    return s;
}

static void *grow(void *p, int n, size_t size) { // capacity doubles at powers of two
    return n & (n - 1) ? p : realloc(p, (n ? n * 2 : 1) * size);
}

void results_line(results *r, const char *path, int number, const char *text) {
    if (!r->nfiles || strcmp(r->files[r->nfiles - 1].path, path)) {
        r->files = grow(r->files, r->nfiles, sizeof *r->files);
        r->files[r->nfiles++] = (file){ .path = strdup(path), .first = r->nhits };
    }
    r->lines = grow(r->lines, r->nlines, sizeof *r->lines);
    r->lines[r->nlines++] = (source_line){ strdup(text), number };
}

hit *results_hit(results *r, int from, int to, int col, int cut, const char *with) {
    const source_line *l = &r->lines[r->nlines - 1];
    hit h = { .file = r->nfiles - 1, .src = r->nlines - 1, .line = l->number, .from = from, .to = to, .col = col, .cut = cut };
    h.text = snippet(l->text, strlen(l->text), from, &h.start);
    int size = strlen(h.text);
    h.len = to - from > size - h.start ? size - h.start : to - from;
    h.with = with ? strdup(with) : NULL;
    r->files[h.file].count++;
    r->files[h.file].left++;
    r->hits = grow(r->hits, r->nhits, sizeof *r->hits);
    r->hits[r->nhits] = h;
    return &r->hits[r->nhits++];
}
