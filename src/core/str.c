#include "str.h"
#include <string.h>

static int lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

char *find_ignore_case(const char *s, const char *what) {
    for (; *s; s++) {
        int i = 0;
        while (what[i] && lower(s[i]) == lower(what[i])) i++;
        if (!what[i]) return (char *)s;
    }
    return NULL;
}

uint64_t hash_bytes(uint64_t before, const void *data, size_t len) {
    const uint8_t *s = data;
    uint64_t h = before ? before : 14695981039346656037u;
    while (len--) h = (h ^ *s++) * 1099511628211u;
    return h;
}
uint64_t hash_text(uint64_t before, const char *s) { return hash_bytes(before, s, strlen(s) + 1); }

uint32_t *utf8_decode(arena *a, const char *str, size_t len, size_t *n) {
    const uint8_t *s = (const uint8_t *)str, *end = s + len;
    uint32_t *out = arena_get(a, (len + 1) * sizeof *out);
    for (*n = 0; s < end;) {
        int more = *s < 0x80 ? 0 : *s >= 0xf0 && *s < 0xf8 ? 3 : *s >= 0xe0 ? 2 : *s >= 0xc0 ? 1 : -1;
        uint32_t c = more <= 0 ? *s : *s & (0x3f >> more);
        s++;
        if (more < 0) c = 0xfffd;
        for (; more > 0; more--) {
            if (s == end || (*s & 0xc0) != 0x80) { c = 0xfffd; break; }
            c = c << 6 | (*s++ & 0x3f);
        }
        out[(*n)++] = c;
    }
    return out;
}

int utf8_put(char *to, uint32_t c) {
    if (c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) c = 0xfffd;
    if (c < 0x80) { to[0] = c; return 1; }
    int n = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    for (int i = n - 1; i; i--, c >>= 6) to[i] = 0x80 | (c & 0x3f);
    to[0] = (0xf00 >> n) | c;
    return n;
}
