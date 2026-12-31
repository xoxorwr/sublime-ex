#include "str.h"
#include "term.h"
#include <math.h>

static GhosttyMods mods_of(uint32_t m) {
    return (m & M_SHIFT ? GHOSTTY_MODS_SHIFT : 0) | (m & M_CTRL ? GHOSTTY_MODS_CTRL : 0) | (m & M_ALT ? GHOSTTY_MODS_ALT : 0);
}

static GhosttyKey key_of(uint32_t k) {
    if (k >= 'a' && k <= 'z') return GHOSTTY_KEY_A + (k - 'a');
    if (k >= '0' && k <= '9') return GHOSTTY_KEY_DIGIT_0 + (k - '0');
    if (k >= K_F1 && k < K_F1 + 15) return GHOSTTY_KEY_F1 + (k - K_F1);
    switch (k) {
    case '`': return GHOSTTY_KEY_BACKQUOTE;
    case '\\': return GHOSTTY_KEY_BACKSLASH;
    case '[': return GHOSTTY_KEY_BRACKET_LEFT;
    case ']': return GHOSTTY_KEY_BRACKET_RIGHT;
    case ',': return GHOSTTY_KEY_COMMA;
    case '=': return GHOSTTY_KEY_EQUAL;
    case '-': return GHOSTTY_KEY_MINUS;
    case '.': return GHOSTTY_KEY_PERIOD;
    case '\'': return GHOSTTY_KEY_QUOTE;
    case ';': return GHOSTTY_KEY_SEMICOLON;
    case '/': return GHOSTTY_KEY_SLASH;
    case ' ': case K_SPACE: return GHOSTTY_KEY_SPACE;
    case K_BACKSPACE: return GHOSTTY_KEY_BACKSPACE;
    case K_TAB: return GHOSTTY_KEY_TAB;
    case K_ENTER: return GHOSTTY_KEY_ENTER;
    case K_ESCAPE: return GHOSTTY_KEY_ESCAPE;
    case K_DELETE: return GHOSTTY_KEY_DELETE;
    case K_INSERT: return GHOSTTY_KEY_INSERT;
    case K_UP: return GHOSTTY_KEY_ARROW_UP;
    case K_DOWN: return GHOSTTY_KEY_ARROW_DOWN;
    case K_LEFT: return GHOSTTY_KEY_ARROW_LEFT;
    case K_RIGHT: return GHOSTTY_KEY_ARROW_RIGHT;
    case K_HOME: return GHOSTTY_KEY_HOME;
    case K_END: return GHOSTTY_KEY_END;
    case K_PAGE_UP: return GHOSTTY_KEY_PAGE_UP;
    case K_PAGE_DOWN: return GHOSTTY_KEY_PAGE_DOWN;
    case K_PAD_ENTER: return GHOSTTY_KEY_NUMPAD_ENTER;
    }
    return GHOSTTY_KEY_UNIDENTIFIED;
}

static void send_key(term *t, uint32_t k, uint32_t mods, int action, const char *utf8) {
    char out[128];
    size_t n = 0, len = strlen(utf8);
    int plain = k < 0x80 ? k : k == K_SPACE ? ' ' : 0;
    ghostty_key_encoder_setopt_from_terminal(t->keys, t->vt);
    ghostty_key_event_set_action(t->key, action);
    ghostty_key_event_set_key(t->key, key_of(k));
    ghostty_key_event_set_mods(t->key, mods_of(mods));
    ghostty_key_event_set_consumed_mods(t->key, len && mods & M_SHIFT ? GHOSTTY_MODS_SHIFT : 0);
    ghostty_key_event_set_utf8(t->key, len ? utf8 : NULL, len);
    ghostty_key_event_set_unshifted_codepoint(t->key, plain);
    if (ghostty_key_encoder_encode(t->keys, t->key, out, sizeof out, &n)) n = 0;
    if (n) term_send(t, out, n);
    else if (action != GHOSTTY_KEY_ACTION_RELEASE && len) term_send(t, utf8, len); // characters we have no key for
}

static term *dragging; // scrolls while the mouse is held outside the grid
static void unselect(term *t) { ghostty_terminal_set(t->vt, GHOSTTY_TERMINAL_OPT_SELECTION, NULL); }

// Also forgets the last click. Before a resize: ghostty keeps blank rows that a click or a
// selection points to, and moves the prompt into the scrollback instead.
void term_unselect(term *t) {
    unselect(t);
    ghostty_selection_gesture_reset(t->gesture, t->vt);
    t->selecting = 0;
    if (dragging == t) dragging = NULL;
}

int term_key(term *t, event *e) {
    static const char shifted[] = "~!@#$%^&*()_+{}|:\"<>?", unshifted[] = "`1234567890-=[]\\;',./";
    key_event k = event_key(e);
    char s[8] = "";
    if (event_type(e) == EV_TEXT) {
        s[k.text >= 32 && k.text != 127 ? utf8_put(s, k.text) : 0] = 0;
        if (*s) send_key(t, t->last_key, 0, GHOSTTY_KEY_ACTION_PRESS, s);
        unselect(t);
        term_to_bottom(t);
        return 1;
    }
    if (!k.pressed) { send_key(t, k.key, k.mods, GHOSTTY_KEY_ACTION_RELEASE, ""); return 1; }
    int shift = k.mods & M_SHIFT, page = t->rows_n - 1;
    if (k.key >= K_MODIFIERS) return 1;
    if (shift && !(k.mods & (M_CTRL | M_ALT))) {
        if (k.key == K_PAGE_UP) { term_scroll(t, -page); return 1; }
        if (k.key == K_PAGE_DOWN) { term_scroll(t, page); return 1; }
        if (k.key == K_HOME) { term_scroll_to(t, 0); return 1; }
        if (k.key == K_END) { term_to_bottom(t); return 1; }
    }
    if (!(k.mods & (M_CTRL | M_ALT)) && (k.key < 0x80000000 || k.key == K_SPACE || (k.key >= K_PAD && k.key < K_PAD_ENTER))) {
        t->last_key = k.key;
        return 0; // comes back as text
    }
    if (k.key < 0x80 || k.key == K_SPACE) { // with ctrl or alt
        char c = k.key == K_SPACE ? ' ' : k.key;
        const char *at = shift ? strchr(unshifted, c) : NULL;
        s[0] = at && *at ? shifted[at - unshifted] : shift && c >= 'a' && c <= 'z' ? c - 32 : c;
        s[1] = 0;
    }
    unselect(t);
    term_to_bottom(t);
    send_key(t, k.key, k.mods, GHOSTTY_KEY_ACTION_PRESS, s);
    return 1;
}

static void paste(term *t, const char *text) {
    size_t len = strlen(text), n = 0, cap = len * 2 + 32;
    arena mem = { 0 };
    char *in = arena_copy(&mem, text, len), *out = arena_get(&mem, cap);
    if (!ghostty_paste_encode(in, len, term_mode(t, GHOSTTY_MODE_BRACKETED_PASTE), out, cap, &n)) term_send(t, out, n);
    term_to_bottom(t);
    arena_free(&mem);
}

int term_copy(term *t) {
    GhosttyTerminalSelectionFormatOptions o = GHOSTTY_INIT_SIZED(GhosttyTerminalSelectionFormatOptions);
    uint8_t *s;
    size_t n;
    o.emit = GHOSTTY_FORMATTER_FORMAT_PLAIN;
    o.trim = o.unwrap = true;
    if (ghostty_terminal_selection_format_alloc(t->vt, NULL, o, &s, &n)) return 0;
    clipboard_copy((const char *)s, n);
    ghostty_free(NULL, s, n);
    return 1;
}

void term_focus(term *t, int on) {
    char s[8];
    size_t n;
    if (term_mode(t, GHOSTTY_MODE_FOCUS_EVENT) && !ghostty_focus_encode(on ? GHOSTTY_FOCUS_GAINED : GHOSTTY_FOCUS_LOST, s, sizeof s, &n)) term_send(t, s, n);
}

// Mouse. Programs that ask for it get it, unless shift is held.
static int wanted(term *t, uint32_t mods) {
    bool on = false;
    ghostty_terminal_get(t->vt, GHOSTTY_TERMINAL_DATA_MOUSE_TRACKING, &on);
    return on && !(mods & M_SHIFT);
}

static void send_mouse(term *t, GhosttyMouseAction action, int button, mouse_event m) {
    char out[64];
    size_t n = 0;
    bool held = t->buttons != 0;
    ghostty_mouse_encoder_setopt_from_terminal(t->mice, t->vt);
    ghostty_mouse_encoder_setopt(t->mice, GHOSTTY_MOUSE_ENCODER_OPT_ANY_BUTTON_PRESSED, &held);
    ghostty_mouse_event_set_action(t->mouse, action);
    if (button) ghostty_mouse_event_set_button(t->mouse, button); else ghostty_mouse_event_clear_button(t->mouse);
    ghostty_mouse_event_set_mods(t->mouse, mods_of(m.mods));
    ghostty_mouse_event_set_position(t->mouse, (GhosttyMousePosition){ fmax(m.x, 0), fmax(m.y, 0) });
    if (!ghostty_mouse_encoder_encode(t->mice, t->mouse, out, sizeof out, &n)) term_send(t, out, n);
}

static int button_of(int b) { return b == B_LEFT ? GHOSTTY_MOUSE_BUTTON_LEFT : b == B_RIGHT ? GHOSTTY_MOUSE_BUTTON_RIGHT : GHOSTTY_MOUSE_BUTTON_MIDDLE; }

static GhosttyPointCoordinate cell_at(term *t, mouse_event m) {
    int x = floor(m.x / look.cell_w), y = floor(m.y / look.cell_h);
    return (GhosttyPointCoordinate){ x < 0 ? 0 : x >= t->cols ? t->cols - 1 : x, y < 0 ? 0 : y >= t->rows_n ? t->rows_n - 1 : y };
}

static void gesture(term *t, GhosttySelectionGestureEvent e, mouse_event m) {
    GhosttyPoint p = { .tag = GHOSTTY_POINT_TAG_VIEWPORT, .value.coordinate = cell_at(t, m) };
    GhosttyGridRef ref = GHOSTTY_INIT_SIZED(GhosttyGridRef);
    GhosttySurfacePosition pos = { m.x, m.y };
    GhosttySelectionGestureGeometry geo = { t->cols, look.cell_w, 0, t->rows_n * look.cell_h };
    GhosttySelection sel = GHOSTTY_INIT_SIZED(GhosttySelection);
    uint64_t ns = now() * 1e9, repeat = 500000000;
    double near = look.cell_w;
    int have = !ghostty_terminal_grid_ref(t->vt, p, &ref);
    if (e != t->tick && have) ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_REF, &ref);
    if (e != t->release) ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_POSITION, &pos);
    if (e == t->press) {
        ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_TIME_NS, &ns);
        ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_REPEAT_INTERVAL_NS, &repeat);
        ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_REPEAT_DISTANCE, &near);
    }
    if (e == t->drag || e == t->tick) ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_GEOMETRY, &geo);
    if (e == t->tick) ghostty_selection_gesture_event_set(e, GHOSTTY_SELECTION_GESTURE_EVENT_OPT_VIEWPORT, &p.value.coordinate);
    int made = !ghostty_selection_gesture_event(t->gesture, t->vt, e, e == t->release ? NULL : &sel);
    if (made && e != t->release) ghostty_terminal_set(t->vt, GHOSTTY_TERMINAL_OPT_SELECTION, &sel);
    else if (e != t->release) unselect(t);
}


static int autoscroll(void *unused) {
    (void)unused;
    term *t = dragging;
    GhosttySelectionGestureAutoscroll way = GHOSTTY_SELECTION_GESTURE_AUTOSCROLL_NONE;
    if (!t) return 0;
    ghostty_selection_gesture_get(t->gesture, t->vt, GHOSTTY_SELECTION_GESTURE_DATA_AUTOSCROLL, &way);
    if (way) {
        gesture(t, t->tick, (mouse_event){ .x = t->mx, .y = t->my });
        t->changed(t->panel);
    }
    after(40, autoscroll);
    return 0;
}

void term_press(term *t, mouse_event m) {
    if (m.button > B_MIDDLE) return;
    t->buttons |= 1 << m.button;
    if (wanted(t, m.mods)) { send_mouse(t, GHOSTTY_MOUSE_ACTION_PRESS, button_of(m.button), m); return; }
    if (m.button != 1) return;
    t->selecting = 1;
    t->mx = m.x;
    t->my = m.y;
    gesture(t, t->press, m);
    if (!dragging) after(40, autoscroll);
    dragging = t;
}

void term_release(term *t, mouse_event m) {
    if (m.button > B_MIDDLE) return;
    t->buttons &= ~(1 << m.button);
    if (t->selecting) {
        gesture(t, t->release, m);
        t->selecting = 0;
        dragging = NULL;
    } else if (wanted(t, m.mods)) send_mouse(t, GHOSTTY_MOUSE_ACTION_RELEASE, button_of(m.button), m);
}

static term *pasting;
static void on_paste(const char *s) {
    term *t = pasting;
    pasting = NULL;
    if (!s || !t) return;
    paste(t, s);
    t->changed(t->panel);
}
void term_paste_clipboard(term *t) { pasting = t; clipboard_paste(on_paste); }

void term_let_go(term *t) {
    if (dragging == t) dragging = NULL;
    if (pasting == t) pasting = NULL;
}

void term_motion(term *t, mouse_event m) {
    t->mx = m.x;
    t->my = m.y;
    if (t->selecting) { gesture(t, t->drag, m); return; }
    int b = 0;
    for (int i = 1; i <= 3 && !b; i++) if (t->buttons & 1 << i) b = button_of(i);
    if (wanted(t, 0)) send_mouse(t, GHOSTTY_MOUSE_ACTION_MOTION, b, m);
}

void term_wheel(term *t, double lines, mouse_event m) {
    GhosttyTerminalScreen screen = GHOSTTY_TERMINAL_SCREEN_PRIMARY;
    t->wheel += lines;
    int n = t->wheel;
    t->wheel -= n;
    if (!n) return;
    ghostty_terminal_get(t->vt, GHOSTTY_TERMINAL_DATA_ACTIVE_SCREEN, &screen);
    if (wanted(t, m.mods)) {
        int steps = abs(n) / 3 + (abs(n) % 3 != 0);
        while (steps--) send_mouse(t, GHOSTTY_MOUSE_ACTION_PRESS, n < 0 ? GHOSTTY_MOUSE_BUTTON_FOUR : GHOSTTY_MOUSE_BUTTON_FIVE, m);
    } else if (screen == GHOSTTY_TERMINAL_SCREEN_ALTERNATE) // less, man: no scrollback, so arrows
        for (int i = abs(n); i; i--) send_key(t, n < 0 ? K_UP : K_DOWN, 0, GHOSTTY_KEY_ACTION_PRESS, "");
    else term_scroll(t, n);
}
