// Same rules as VS Code: all upper, all lower or first letter; parts split by
// "-" or "_" are handled one by one if both sides have as many. ASCII letters only.
#include "keep_case.h"
#include <string.h>

static int upper(char c) { return c >= 'A' && c <= 'Z'; }
static int lower(char c) { return c >= 'a' && c <= 'z'; }

static void like(const char *m, int n, char *s, int len) {
    int up = 0, low = 0;
    for (int i = 0; i < n; i++) { up += upper(m[i]); low += lower(m[i]); }
    if (!len || (!up && !low)) return;
    for (int i = 0; i < len; i++) {
        if (!low && lower(s[i])) s[i] -= 32;
        if (!up && upper(s[i])) s[i] += 32;
    }
    if (upper(m[0]) && lower(s[0])) s[0] -= 32;
    if (lower(m[0]) && upper(s[0])) s[0] += 32;
}

static int parts(const char *s, int n, char sep) {
    int c = 1;
    for (int i = 0; i < n; i++) c += s[i] == sep;
    return c;
}

char *keep_case(arena *mem, const char *m, int n, const char *to) {
    int len = strlen(to);
    char *out = arena_copy(mem, to, len), *s = out, sep = 0;
    int dash = parts(m, n, '-'), line = parts(m, n, '_');
    if (dash > 1 && line == 1 && dash == parts(to, len, '-')) sep = '-';
    if (line > 1 && dash == 1 && line == parts(to, len, '_')) sep = '_';
    if (!sep) { like(m, n, out, len); return out; }
    for (const char *end = m + n; s; ) {
        const char *a = memchr(m, sep, end - m);
        char *b = strchr(s, sep);
        like(m, a ? a - m : end - m, s, b ? b - s : (int)strlen(s));
        if (!a || !b) break;
        m = a + 1;
        s = b + 1;
    }
    return out;
}
