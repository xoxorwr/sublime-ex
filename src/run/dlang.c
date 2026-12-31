// Names of D functions, which lldb leaves as they are in the program: _D4game3app5frameFiZv is game.app.frame.
// See "Name Mangling" in the D specification. Types and template arguments are only skipped.
#include "run.h"
#include <ctype.h>

typedef struct { const char *all, *s; int depth; } reader; // s: NULL once it made no sense
static void type(reader *r);
static int names(reader *r, arena *a, char **out);

static int number(reader *r) {
    int n = 0;
    if (!isdigit((unsigned char)*r->s)) { r->s = NULL; return 0; }
    for (; isdigit((unsigned char)*r->s); r->s++) if ((n = n * 10 + *r->s - '0') > 1 << 20) { r->s = NULL; return 0; }
    return n;
}

// Q and a distance back, in base 26 with a small letter as the last digit: the same as there.
static const char *back(reader *r) {
    const char *q = r->s++;
    int n = 0;
    for (;; r->s++) {
        int c = (unsigned char)*r->s;
        if (!isalpha(c) || n > 1 << 20) { r->s = NULL; return NULL; }
        n = n * 26 + (islower(c) ? c - 'a' : c - 'A');
        if (islower(c)) break;
    }
    r->s++;
    if (!n || n > q - r->all) { r->s = NULL; return NULL; }
    return q - n;
}

static int is_name(const reader *r) { // does one start here
    if (!r->s) return 0;
    if (isdigit((unsigned char)*r->s) || !strncmp(r->s, "__T", 3) || !strncmp(r->s, "__U", 3)) return 1;
    reader at = *r;
    const char *to = *r->s == 'Q' ? back(&at) : NULL;
    return to && isdigit((unsigned char)*to);
}

static void method(reader *r) { // M and what its object is: const, shared...
    if (!r->s || *r->s != 'M') return;
    r->s++;
    while (*r->s && (strchr("xyO", *r->s) || !strncmp(r->s, "Ng", 2))) r->s += *r->s == 'N' ? 2 : 1;
}

static void symbol(reader *r) { // with its type
    if (!strncmp(r->s, "_D", 2)) r->s += 2;
    names(r, &scratch, NULL);
    method(r);
    if (r->s && *r->s == 'Z') r->s++;
    else type(r);
}

static void value(reader *r) {
    if (!r->s || ++r->depth > 200) { r->s = NULL; return; }
    char c = *r->s;
    if (c == 'n') r->s++;
    else if (c == 'i' || c == 'N') { r->s++; number(r); }
    else if (isdigit((unsigned char)c)) number(r);
    else if (c == 'e' || c == 'c') { // a real number, or two
        for (int i = 0; r->s && i < (c == 'c' ? 2 : 1); i++) {
            r->s++; // e, c
            if (!strncmp(r->s, "NAN", 3)) { r->s += 3; continue; }
            if (*r->s == 'N') r->s++;
            if (!strncmp(r->s, "INF", 3)) { r->s += 3; continue; }
            r->s += strspn(r->s, "0123456789ABCDEF");
            if (*r->s != 'P') { r->s = NULL; break; }
            if (*++r->s == 'N') r->s++;
            number(r);
        }
    } else if (c == 'a' || c == 'w' || c == 'd') { // text
        r->s++;
        int n = number(r) * 2;
        if (!r->s || *r->s != '_' || (int)strspn(r->s + 1, "0123456789abcdefABCDEF") < n) { r->s = NULL; return; }
        r->s += 1 + n;
    } else if (c == 'A' || c == 'S') {
        r->s++;
        for (int n = number(r); r->s && n > 0; n--) value(r);
    } else if (c == 'f') { r->s++; symbol(r); }
    else r->s = NULL;
    r->depth--;
}

static void arguments(reader *r) { // of a template
    while (r->s && *r->s != 'Z') {
        if (*r->s == 'H') r->s++;
        char c = *r->s++;
        if (c == 'T') type(r);
        else if (c == 'V') { type(r); value(r); }
        else if (c == 'X') { int n = number(r); if (r->s) r->s = (int)strlen(r->s) >= n ? r->s + n : NULL; }
        else if (c == 'S') {
            if (!strncmp(r->s, "_D", 2)) symbol(r);
            else names(r, &scratch, NULL);
        } else r->s = NULL;
    }
    if (r->s) r->s++;
}

static char *name(reader *r, arena *a) {
    if (++r->depth > 200) { r->s = NULL; return ""; }
    char *out = "";
    if (*r->s == 'Q') {
        reader there = { r->all, back(r), r->depth };
        if (there.s) out = name(&there, a);
        if (!there.s) r->s = NULL;
    } else if (*r->s == '_') { // a template
        r->s += 3;
        if (is_name(r)) out = name(r, a); else r->s = NULL;
        arguments(r);
    } else {
        int n = number(r);
        if (r->s && (int)strlen(r->s) < n) r->s = NULL;
        if (r->s && n > 3 && (!strncmp(r->s, "__T", 3) || !strncmp(r->s, "__U", 3))) { // the way older compilers put it
            reader in = { r->all, r->s + 3, r->depth };
            if (is_name(&in)) out = name(&in, a);
        } else if (r->s) out = arena_copy(a, r->s, n);
        if (r->s) r->s += n;
    }
    r->depth--;
    return out;
}

static void function(reader *r) { // its attributes and parameters
    if (!strchr("FUWVRY", *r->s) || !*r->s) { r->s = NULL; return; }
    r->s++;
    while (*r->s == 'N' && r->s[1] && strchr("abcdefijlm", r->s[1])) r->s += 2;
    while (r->s && !strchr("XYZ", *r->s)) {
        while (*r->s && (strchr("IJKLM", *r->s) || !strncmp(r->s, "Nk", 2))) r->s += *r->s == 'N' ? 2 : 1;
        type(r);
    }
    if (r->s) r->s += *r->s != 0;
}

static void type(reader *r) {
    if (!r->s || !*r->s || ++r->depth > 200) { r->s = NULL; return; }
    char c = *r->s;
    if (c == 'Q') back(r);
    else if (strchr("FUWVRY", c)) { function(r); type(r); }
    else {
        r->s++;
        if (strchr("xyOAP", c)) type(r);
        else if (c == 'G') { number(r); type(r); }
        else if (c == 'H') { type(r); type(r); }
        else if (c == 'N') { char k = *r->s; r->s = k && strchr("ghn", k) ? r->s + 1 : NULL; if (k != 'n') type(r); }
        else if (c == 'z') r->s = *r->s && strchr("ik", *r->s) ? r->s + 1 : NULL;
        else if (c == 'D') { while (*r->s && (strchr("xyO", *r->s) || !strncmp(r->s, "Ng", 2))) r->s += *r->s == 'N' ? 2 : 1; type(r); }
        else if (strchr("CSETI", c)) names(r, &scratch, NULL);
        else if (c == 'B') { if (isdigit((unsigned char)*r->s)) for (int n = number(r); r->s && n > 0; n--) type(r); else { while (r->s && *r->s != 'Z') type(r); if (r->s) r->s++; } }
        else if (!strchr("vghstiklmfdeopjqrcbauwn", c)) r->s = NULL;
    }
    r->depth--;
}

// a.b.c; out may be NULL. In a function there can be another: its name follows the parameters of the outer one.
static int names(reader *r, arena *a, char **out) {
    int n = 0;
    const char *last = "";
    if (++r->depth > 200) r->s = NULL;
    while (is_name(r)) {
        while (*r->s == '0') r->s++; // no name
        if (!is_name(r)) break;
        char *one = name(r, a);
        int again = !strcmp(one, last); // a template and the function in it
        last = one;
        if (out && r->s && !again) *out = arena_text(a, "%s%s%s", *out, n ? "." : "", !strcmp(one, "__ctor") ? "this" : !strcmp(one, "__dtor") ? "~this" : one);
        n++;
        if (!r->s || !*r->s || !strchr("MFUWVRY", *r->s)) continue;
        reader in = *r;
        method(&in);
        function(&in);
        if (is_name(&in)) *r = in;
    }
    if (!n) r->s = NULL;
    r->depth--;
    return n;
}

const char *dlang_name(arena *a, const char *s) {
    if (strncmp(s, "_D", 2) || !isdigit((unsigned char)s[2])) return s;
    if (!strcmp(s, "_Dmain")) return "main";
    reader r = { s, s + 2, 0 };
    char *out = "";
    names(&r, a, &out);
    return r.s ? out : s;
}
