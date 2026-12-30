// Ctrl+click: opens the file, or the web address, under the mouse.
#include "term.h"
#include <ctype.h>

static int is_url(const char *s) { return !strncmp(s, "https://", 8) || !strncmp(s, "http://", 7); }

// "path", "path:12" or "path:12:5", relative to where the program in front runs.
static int open_path(term *t, char *s) {
    char dir[4096] = "", path[8192], msg[8300];
    int at[2] = { 1, 1 }, n = strlen(s);
    for (int found = 0; found < 2; found++) {
        int i = n;
        while (i && isdigit((unsigned char)s[i - 1])) i--;
        if (i == n || i < 2 || s[i - 1] != ':') break;
        at[1] = found ? at[0] : 1;
        at[0] = atoi(s + i);
        s[n = i - 1] = 0;
    }
    pty_dir(t->shell, dir, sizeof dir);
    const char *home = getenv("HOME");
    const char *tries[] = { s, (*s == 'a' || *s == 'b') && s[1] == '/' ? s + 2 : NULL }; // git's a/ and b/
    for (int i = 0; i < 2 && tries[i] && *tries[i]; i++) {
        if (*s == '/') snprintf(path, sizeof path, "%s", s);
        else if (*s == '~' && s[1] == '/' && home) snprintf(path, sizeof path, "%s%s", home, s + 1);
        else snprintf(path, sizeof path, "%s/%s", dir, tries[i]);
        if (path_is_file(path)) return ipc_send(msg, snprintf(msg, sizeof msg, "open 0 %d %d %s", at[0], at[1], path));
    }
    return 0;
}

int term_open_link(term *t, int x, int y) {
    static const uint32_t around[] = { ' ', '\t', '"', '\'', '`', '(', ')', '[', ']', '{', '}', '<', '>', '|', ',', 0x2502 };
    GhosttyPoint p = { .tag = GHOSTTY_POINT_TAG_VIEWPORT, .value.coordinate = { x, y } };
    GhosttyTerminalSelectWordOptions w = GHOSTTY_INIT_SIZED(GhosttyTerminalSelectWordOptions);
    GhosttyTerminalSelectionFormatOptions o = GHOSTTY_INIT_SIZED(GhosttyTerminalSelectionFormatOptions);
    GhosttySelection sel = GHOSTTY_INIT_SIZED(GhosttySelection);
    char s[2100], msg[2200];
    size_t n = 0;
    w.ref = GHOSTTY_INIT_SIZED(GhosttyGridRef);
    if (ghostty_terminal_grid_ref(t->vt, p, &w.ref)) return 0;
    if (ghostty_grid_ref_hyperlink_uri(&w.ref, (uint8_t *)s, 2048, &n) || !n) {
        w.boundary_codepoints = around;
        w.boundary_codepoints_len = sizeof around / sizeof *around;
        o.emit = GHOSTTY_FORMATTER_FORMAT_PLAIN;
        o.trim = o.unwrap = true;
        o.selection = &sel;
        if (ghostty_terminal_select_word(t->vt, &w, &sel) ||
            ghostty_terminal_selection_format_buf(t->vt, o, (uint8_t *)s, 2048, &n)) return 0;
    }
    while (n && strchr(".:;!?", s[n - 1])) n--;
    s[n] = 0;
    if (!n) return 0;
    if (is_url(s)) return ipc_send(msg, snprintf(msg, sizeof msg, "url %s", s));
    return open_path(t, s);
}
