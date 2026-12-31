// Sublime's * also matches slashes, and a pattern fits at any depth unless it starts with /.
#include "filters.h"
#include <string.h>

void filters_copy(filters *f, const char *pattern) {
    char *copy = arena_copy(f->mem, pattern, strlen(pattern));
    arena_add(f->mem, f->list, f->n) = copy;
}

static void push(filters *f, const char *folder, const char *p, int contents) {
    int n = strlen(folder);
    while (n && folder[n - 1] == '/') n--;
    char *s = arena_text(f->mem, "%.*s%s%s", n, folder, *folder ? "/" : "", p);
    arena_add(f->mem, f->list, f->n) = s;
    if (contents) { s = arena_text(f->mem, "%s/*", s); arena_add(f->mem, f->list, f->n) = s; }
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
        char *q = arena_copy(f->mem, p, strlen(p));
        replace(q, "/**/", i ? "/*/" : "/");
        if (!here) push(f, "", q, contents);
        else for (int j = 0; j < nfolders; j++) push(f, folders[j], q, contents);
    }
}

static void braces(filters *f, const char *p, int n, char **folders, int nfolders, int contents) { // {a,b}
    const char *close = memchr(p, '}', n), *open = close;
    while (open && open > p && *open != '{') open--;
    if (!open || *open != '{') {
        one(f, arena_copy(f->mem, p, n), folders, nfolders, contents);
        return;
    }
    for (const char *a = open + 1, *b; a <= close; a = b + 1) {
        for (b = a; b < close && *b != ',';) b++;
        while (*a == ' ') a++;
        char *s = arena_text(f->mem, "%.*s%.*s%.*s", (int)(open - p), p, b > a ? (int)(b - a) : 0, a, (int)(p + n - close - 1), close + 1);
        braces(f, s, strlen(s), folders, nfolders, contents);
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
