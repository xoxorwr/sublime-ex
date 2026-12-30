// Sublime's * also matches slashes, and a pattern fits at any depth unless it starts with /.
#include "filters.h"
#include "str.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void filters_copy(filters *f, const char *pattern) {
    f->list = realloc(f->list, (f->n + 1) * sizeof *f->list);
    f->list[f->n++] = strdup(pattern);
}

void filters_free(filters *f) {
    for (int i = 0; i < f->n; i++) free(f->list[i]);
    free(f->list);
    *f = (filters){ 0 };
}

static void push(filters *f, const char *folder, const char *p, int contents) {
    int n = strlen(folder), len = n + strlen(p) + 4;
    char *s = malloc(len);
    while (n && folder[n - 1] == '/') n--;
    snprintf(s, len, "%.*s%s%s", n, folder, *folder ? "/" : "", p);
    filters_copy(f, s);
    if (contents) { strcat(s, "/*"); filters_copy(f, s); }
    free(s);
}

static void replace(char *p, const char *what, const char *with) { // with is not longer
    int n = strlen(what), m = strlen(with);
    while ((p = strstr(p, what))) { memcpy(p, with, m); memmove(p + m, p + n, strlen(p + n) + 1); p += m - 1; }
}

static void one(filters *f, char *p, char **folders, int nfolders, int contents) { // changes p
    int here = !strncmp(p, "./", 2), n;
    if (here) p += 2;
    while (!strncmp(p, "**/", 3)) p += 3;
    while (*p == '/') p++;
    for (n = strlen(p); n && p[n - 1] == '/';) p[--n] = 0;
    if (n > 2 && !strcmp(p + n - 3, "/**")) p[n - 3] = 0;
    if (!*p || !strcmp(p, "**")) return;
    int deep = strstr(p, "/**/") != NULL; // any number of folders, or none
    for (int i = 0; i <= deep; i++) {
        char *q = strdup(p);
        replace(q, "/**/", i ? "/*/" : "/");
        if (!here) push(f, "", q, contents);
        else for (int j = 0; j < nfolders; j++) push(f, folders[j], q, contents);
        free(q);
    }
}

static void braces(filters *f, const char *p, int n, char **folders, int nfolders, int contents) { // {a,b}
    const char *close = memchr(p, '}', n), *open = close;
    while (open && open > p && *open != '{') open--;
    if (!open || *open != '{') {
        char *s = copy_part(p, n);
        one(f, s, folders, nfolders, contents);
        free(s);
        return;
    }
    for (const char *a = open + 1, *b; a <= close; a = b + 1) {
        for (b = a; b < close && *b != ',';) b++;
        while (*a == ' ') a++;
        char *s = malloc(n + 1);
        int len = snprintf(s, n + 1, "%.*s%.*s%.*s", (int)(open - p), p, b > a ? (int)(b - a) : 0, a, (int)(p + n - close - 1), close + 1);
        braces(f, s, len, folders, nfolders, contents);
        free(s);
    }
}

void filters_add(filters *f, const char *text, char **folders, int nfolders, int contents) {
    for (const char *p = text, *e; *p; p = *e ? e + 1 : e) {
        int depth = 0;
        for (e = p; *e && (*e != ',' || depth > 0); e++) depth += (*e == '{') - (*e == '}');
        const char *a = p, *b = e;
        while (a < b && *a == ' ') a++;
        while (b > a && b[-1] == ' ') b--;
        if (b > a) braces(f, a, b - a, folders, nfolders, contents);
    }
}
