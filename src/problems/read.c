#include "read.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *blanks(const char *s) { return s + strspn(s, " \t"); }
static int digit(char c) { return c >= '0' && c <= '9'; }

static int starts(const char *s, const char *word) { // word is in lower case
    while (*word && tolower((unsigned char)*s) == *word) { s++; word++; }
    return !*word;
}

// "error: text", "Error: text", "error[E0308]: text", "error C2143: text". Returns the kind and moves to the text, or -1.
static int severity(const char **at) {
    static const struct { const char *word; int kind; } all[] = {
        { "fatal error", P_ERROR }, { "syntax error", P_ERROR }, { "error", P_ERROR }, { "warning", P_WARNING },
        { "deprecation", P_WARNING }, { "note", P_NOTE }, { "hint", P_NOTE },
    };
    const char *s = blanks(*at);
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        if (!starts(s, all[i].word)) continue;
        s += strlen(all[i].word);
        if (*s == '[') s += strcspn(s, "]") + 1 - !strchr(s, ']');
        else if (*s == ' ' && isupper((unsigned char)s[1])) {
            const char *code = s + 1;
            while (isupper((unsigned char)*code)) code++;
            if (digit(*code)) s = code + strspn(code, "0123456789");
        }
        if (*s != ':') return -1;
        *at = blanks(s + 1);
        return all[i].kind;
    }
    return -1;
}

// The next "path:12:", "path:12:5:", "path(12)", "path(12,5)" or "path(12:5)" from `from` on.
static char *place(char *s, char *from, found *f, char **rest) {
    for (char *c = from; *c; c++) {
        if ((*c != ':' && *c != '(') || !digit(c[1]) || c == s) continue;
        char *end;
        int line = strtol(c + 1, &end, 10), col = 0;
        if ((*end == ':' || (*end == ',' && *c == '(')) && digit(end[1])) col = strtol(end + 1, &end, 10);
        if (*c == '(' ? *end != ')' : *end && *end != ':') continue;
        if (*end) end++;
        if (*c == '(' && *end == ':') end++;
        char *start = (char *)blanks(s);
        for (char *k = start; k + 1 < c; k++) if (*k == ':' && k[1] == ' ') start = k + 2; // "ld: path:12:"
        if (start >= c) continue;
        f->path = start;
        f->line = line;
        f->col = col;
        *rest = end;
        return c;
    }
    return NULL;
}

static void enter(reading *r, const char *path) {
    int n = strlen(path);
    while (n && strchr("'`\"", path[n - 1])) n--;
    if (r->ndirs == 6 || !n) return;
    const char *in = *path != '/' && r->ndirs ? r->dirs[r->ndirs - 1] : "";
    int k = snprintf(r->dirs[r->ndirs], sizeof *r->dirs, "%s%s%.*s", in, *in ? "/" : "", n, path);
    if (k < (int)sizeof *r->dirs) r->ndirs++;
}

static void detail(const char *text, found_fn *add, void *arg) { add(arg, &(found){ .kind = P_DETAIL, .text = text }); }

// Below the place, Rust draws: "5 | code", "  |   ---  ^^^ why", "  = note: text", "help: text". An empty line ends it.
static int read_rust(reading *r, const char *s, found_fn *add, void *arg) {
    const char *t = blanks(s);
    int code = digit(*t);
    if (!*t) { r->rust = 0; return 1; }
    t = blanks(t + strspn(t, "0123456789"));
    if (starts(s, "help: ")) { r->fix = 1; detail(s, add, arg); return 1; }
    if (starts(t, "= note: ")) { if (!strstr(t, "on by default")) detail(t + 8, add, arg); return 1; }
    if (starts(t, "= help: ")) { detail(t + 2, add, arg); return 1; }
    if (code && *t && strchr("|+~", *t) && r->fix) { r->fix = 0; detail(blanks(t + 1), add, arg); return 1; }
    if (!code && *t == '|') {
        t += strspn(t, " |^-+~_");
        if (*t) detail(t, add, arg);
        return 1;
    }
    return code;
}

static void read_line(reading *r, found_fn *add, void *arg) {
    char *s = r->line, *at, *c, *rest;
    found f = { .kind = -1 };
    r->since++;
    if ((at = strstr(s, "Entering directory "))) { enter(r, at + 20); return; }
    if (strstr(s, "Leaving directory ")) { if (r->ndirs) r->ndirs--; return; }
    if (s[0] == '#' && s[1] == ' ') { r->go = 1; return; }
    if (r->rust && read_rust(r, s, add, arg)) return;
    if (*s != '\t') r->more = 0;
    const char *t = blanks(s);
    if (*t == '^' && r->since == 2) { add(arg, &(found){ .kind = P_COLUMN, .col = t - s + 1 }); return; }
    if (!strncmp(t, "--> ", 4)) {
        if (r->kind >= 0 && place((char *)t + 4, (char *)t + 4, &f, &rest)) {
            ((char *)f.path)[strcspn(f.path, ":")] = 0;
            f.kind = r->kind;
            f.text = r->text;
            r->since = 0;
            r->rust = 1;
            add(arg, &f);
        }
        r->kind = -1;
        r->fix = 0;
        return;
    }
    const char *text = s;
    int kind = severity(&text);
    if (kind >= 0) { r->kind = kind; snprintf(r->text, sizeof r->text, "%s", text); return; }
    for (char *from = s; (c = place(s, from, &f, &rest)); from = c + 1) {
        const char *linker = strstr(rest, "undefined reference to ");
        text = rest;
        if ((kind = severity(&text)) >= 0) f.kind = kind;
        else if (linker) { f.kind = P_ERROR; text = linker; }
        else if (starts(blanks(rest), "*** ")) { f.kind = P_ERROR; text = blanks(rest) + 4; } // make
        else if (!strncmp(rest, "     ", 5) && r->since < 5) { f.kind = P_NOTE; text = blanks(rest); } // D
        else if (r->go && *rest == ' ') { f.kind = *s == '\t' ? P_NOTE : P_ERROR; r->more = 1; text = blanks(rest); }
        if (f.kind < 0 || !*text || starts(text, "each undeclared identifier is")) continue;
        *c = 0;
        for (int n = strlen(text); n && text[n - 1] == ' '; n--) ((char *)text)[n - 1] = 0;
        f.text = text;
        r->since = 0;
        add(arg, &f);
        return;
    }
    if (r->more) detail(t, add, arg);
}

void reading_reset(reading *r) { memset(r, 0, sizeof *r); r->kind = -1; r->since = 100; }

enum { E_NONE, E_START, E_CONTROL, E_TITLE, E_ONE }; // inside "ESC", "ESC [ 1 ; 31 m", "ESC ] ... BEL", "ESC ( B"

void reading_feed(reading *r, const char *s, size_t n, found_fn *add, void *arg) {
    for (const char *end = s + n; s < end; s++) {
        unsigned char c = *s;
        switch (r->escape) {
        case E_START: r->escape = c == '[' ? E_CONTROL : c == ']' ? E_TITLE : c == '(' ? E_ONE : E_NONE; continue;
        case E_CONTROL: if (c >= 0x40 && c < 0x7f) r->escape = E_NONE; continue;
        case E_TITLE: if (c == 7) r->escape = E_NONE; else if (c == 27) r->escape = E_START; continue;
        case E_ONE: r->escape = E_NONE; continue;
        }
        if (c == 27) r->escape = E_START;
        else if (c == '\r') r->back = 1;
        else if (c == '\n') {
            r->line[r->n] = 0;
            read_line(r, add, arg);
            r->n = r->back = 0;
        } else {
            if (r->back) r->n = r->back = 0; // written over, like a progress bar
            if ((c >= 32 || c == '\t') && r->n < (int)sizeof r->line - 1) r->line[r->n++] = c;
        }
    }
}
