#include "json.h"
#include "str.h"
#include <stdlib.h>
#include <string.h>

enum { MAX_DEPTH = 64 };
typedef struct { arena *a; const char *s; int depth; } reader;

static void blanks(reader *r) { while (*r->s && strchr(" \t\r\n", *r->s)) r->s++; }
static int word(reader *r, const char *w) {
    size_t n = strlen(w);
    if (strncmp(r->s, w, n)) return 0;
    r->s += n;
    return 1;
}

static int hex4(const char *s, uint32_t *out) {
    *out = 0;
    for (int i = 0; i < 4; i++) {
        char c = s[i];
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) return 0;
        *out = *out << 4 | v;
    }
    return 1;
}

static char *string(reader *r) { // at the quote
    const char *end = r->s + 1;
    while (*end && *end != '"') end += end[0] == '\\' && end[1] ? 2 : 1;
    if (!*end) return NULL;
    char *out = arena_get(r->a, end - r->s), *o = out; // never longer than it was written
    for (const char *s = r->s + 1; s < end; s++) {
        if (*s != '\\') { *o++ = *s; continue; }
        static const char from[] = "bfnrt", to[] = "\b\f\n\r\t";
        const char *at = strchr(from, *++s);
        uint32_t c, low;
        if (at) *o++ = to[at - from];
        else if (*s != 'u') *o++ = *s;
        else {
            if (!hex4(s + 1, &c)) return NULL;
            s += 4;
            if (c >> 10 == 0x36 && s[1] == '\\' && s[2] == 'u' && hex4(s + 3, &low) && low >> 10 == 0x37) {
                c = 0x10000 + ((c & 0x3ff) << 10 | (low & 0x3ff));
                s += 6;
            }
            if (!c || c >> 11 == 0x1b) c = 0xfffd; // zero would end our text
            o += utf8_put(o, c);
        }
    }
    r->s = end + 1;
    return out;
}

static json *value(reader *r) {
    json *j = arena_get(r->a, sizeof *j);
    blanks(r);
    j->raw = r->s;
    if (*r->s == '"') {
        j->type = J_TEXT;
        if (!(j->text = string(r))) return NULL;
    } else if (*r->s == '{' || *r->s == '[') {
        char close = *r->s++ == '{' ? '}' : ']';
        json **at = &j->first;
        j->type = close == '}' ? J_OBJECT : J_LIST;
        if (++r->depth > MAX_DEPTH) return NULL;
        blanks(r);
        while (*r->s != close) {
            char *key = NULL;
            if (at != &j->first && *r->s++ != ',') return NULL;
            blanks(r);
            if (close == '}') {
                if (*r->s != '"' || !(key = string(r))) return NULL;
                blanks(r);
                if (*r->s++ != ':') return NULL;
            }
            if (!(*at = value(r))) return NULL;
            (*at)->key = key;
            at = &(*at)->next;
            blanks(r);
        }
        r->s++;
        r->depth--;
    } else if (word(r, "true")) { j->type = J_BOOL; j->number = 1; }
    else if (word(r, "false")) j->type = J_BOOL;
    else if (!word(r, "null")) {
        char *end;
        if (*r->s != '-' && (*r->s < '0' || *r->s > '9')) return NULL;
        j->type = J_NUMBER;
        j->number = strtod(r->s, &end);
        r->s = end;
    }
    j->raw_len = r->s - j->raw;
    return j;
}

json *json_read(arena *a, const char *s) {
    reader r = { a, s, 0 };
    json *j = value(&r);
    if (!j) return NULL; // it may be past the end
    blanks(&r);
    return *r.s ? NULL : j;
}

json *json_get(const json *j, const char *key) {
    json *k = j && j->type == J_OBJECT ? j->first : NULL;
    while (k && strcmp(k->key, key)) k = k->next;
    return k;
}
const char *json_text(const json *j, const char *key) {
    json *k = json_get(j, key);
    return k && k->type == J_TEXT ? k->text : "";
}
double json_number(const json *j, const char *key, double other) {
    json *k = json_get(j, key);
    return k && (k->type == J_NUMBER || k->type == J_BOOL) ? k->number : other;
}

char *json_quote(arena *a, const char *s) {
    static const char hex[] = "0123456789abcdef";
    char *out = arena_get(a, strlen(s) * 6 + 3), *o = out;
    *o++ = '"';
    for (; *s; s++) {
        unsigned char c = *s;
        if (c < 0x20) { memcpy(o, "\\u00", 4); o[4] = hex[c >> 4]; o[5] = hex[c & 15]; o += 6; continue; }
        if (c == '"' || c == '\\') *o++ = '\\';
        *o++ = c;
    }
    *o = '"';
    return out;
}
