// Ctrl underlines the file, or the web address, under the mouse; a click opens it.
#include "term.h"
#include <ctype.h>

static int is_url(const char *s) { return !strncmp(s, "https://", 8) || !strncmp(s, "http://", 7); }

static int has_letter(const char *s) {
    while (*s && !isalpha((unsigned char)*s)) s++;
    return *s != 0;
}

// "path", "path:12" or "path:12:5", relative to where the program in front runs. One with a line
// that is not there, as in a log that names only the file, is looked up in the project.
static int find_path(term *t, char *s, char *out, size_t cap) {
    char dir[4096] = "", path[8192];
    int at[2] = { 1, 1 }, n = strlen(s), has_line = 0;
    for (int found = 0; found < 2; found++) {
        int i = n;
        while (i && isdigit((unsigned char)s[i - 1])) i--;
        if (i == n || i < 2 || s[i - 1] != ':') break;
        at[1] = found ? at[0] : 1;
        at[0] = atoi(s + i);
        s[n = i - 1] = 0;
        has_line = 1;
    }
    if (t->shell) pty_dir(t->shell, dir, sizeof dir);
    const char *home = getenv("HOME");
    const char *tries[] = { s, (*s == 'a' || *s == 'b') && s[1] == '/' ? s + 2 : NULL }; // git's a/ and b/
    for (int i = 0; i < 2 && tries[i] && *tries[i]; i++) {
        if (*s == '/') snprintf(path, sizeof path, "%s", s);
        else if (*s == '~' && s[1] == '/' && home) snprintf(path, sizeof path, "%s%s", home, s + 1);
        else snprintf(path, sizeof path, "%s/%s", dir, tries[i]);
        if (path_is_file(path)) return snprintf(out, cap, "open 0 %d %d %s", at[0], at[1], path);
    }
    if (has_line && strpbrk(s, "./") && has_letter(s)) return snprintf(out, cap, "seek %d %s", at[0], s); // not localhost:4000
    return 0;
}

static int link_text(term *t, int x, int y, char *s, size_t cap, GhosttyGridRef *ref) { // of a link that a program made
    GhosttyPoint p = { .tag = GHOSTTY_POINT_TAG_VIEWPORT, .value.coordinate = { x, y } };
    size_t n = 0;
    *ref = GHOSTTY_INIT_SIZED(GhosttyGridRef);
    if (x < 0 || x >= t->cols || ghostty_terminal_grid_ref(t->vt, p, ref)) return -1;
    return ghostty_grid_ref_hyperlink_uri(ref, (uint8_t *)s, cap, &n) ? 0 : n;
}

// What to send to open the link at x, y, and the cells it is on. 0: there is none.
static int find(term *t, int x, int y, char *out, size_t cap, span *at) {
    static const uint32_t around[] = { ' ', '\t', '"', '\'', '`', '(', ')', '[', ']', '{', '}', '<', '>', '|', ',', 0x2502 };
    GhosttyTerminalSelectWordOptions w = GHOSTTY_INIT_SIZED(GhosttyTerminalSelectWordOptions);
    GhosttyTerminalSelectionFormatOptions o = GHOSTTY_INIT_SIZED(GhosttyTerminalSelectionFormatOptions);
    GhosttySelection sel = GHOSTTY_INIT_SIZED(GhosttySelection);
    GhosttyGridRef ref;
    GhosttyPointCoordinate c;
    char s[2100], other[2100];
    size_t n = link_text(t, x, y, s, 2048, &w.ref);
    if ((int)n < 0) return 0;
    *at = (span){ x, y, x, y };
    if (n) {
        while (link_text(t, at->x0 - 1, y, other, 2048, &ref) == (int)n && !memcmp(s, other, n)) at->x0--;
        while (link_text(t, at->x1 + 1, y, other, 2048, &ref) == (int)n && !memcmp(s, other, n)) at->x1++;
    } else {
        w.boundary_codepoints = around;
        w.boundary_codepoints_len = sizeof around / sizeof *around;
        o.emit = GHOSTTY_FORMATTER_FORMAT_PLAIN;
        o.trim = o.unwrap = true;
        o.selection = &sel;
        if (ghostty_terminal_select_word(t->vt, &w, &sel) ||
            ghostty_terminal_selection_format_buf(t->vt, o, (uint8_t *)s, 2048, &n)) return 0;
        // It may begin above what is shown, or end below.
        *at = (span){ 0, 0, t->cols - 1, t->rows_n - 1 };
        if (!ghostty_terminal_point_from_grid_ref(t->vt, &sel.start, GHOSTTY_POINT_TAG_VIEWPORT, &c)) { at->x0 = c.x; at->y0 = c.y; }
        if (!ghostty_terminal_point_from_grid_ref(t->vt, &sel.end, GHOSTTY_POINT_TAG_VIEWPORT, &c)) { at->x1 = c.x; at->y1 = c.y; }
        while (n && strchr(".:;!?", s[n - 1])) { n--; at->x1--; }
        if (at->x1 < 0) { at->x1 += t->cols; at->y1--; }
    }
    s[n] = 0;
    if (!n) return 0;
    if (is_url(s)) return snprintf(out, cap, "url %s", s);
    return find_path(t, s, out, cap);
}

int term_link_at(term *t, int x, int y, span *at) {
    char msg[8300];
    return find(t, x, y, msg, sizeof msg, at);
}
int term_open_link(term *t, int x, int y) {
    char msg[8300];
    span at;
    return find(t, x, y, msg, sizeof msg, &at) && ipc_send("%s", msg);
}
