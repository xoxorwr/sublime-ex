#include "term.h"
#include "problems.h"

static void set(term *t, GhosttyTerminalOption o, const void *v) { ghostty_terminal_set(t->vt, o, v); }

static void on_write(GhosttyTerminal vt, void *t, const uint8_t *s, size_t n) { (void)vt; term_send(t, (const char *)s, n); }
static void on_hold(GhosttyTerminal vt, void *t, bool held) { (void)vt; ((term *)t)->hold = held; }

static void on_clipboard(GhosttyTerminal vt, void *t, const GhosttyClipboardWrite *w) {
    (void)vt; (void)t;
    GhosttyClipboardWriteReply reply = { .size = sizeof reply, .result = GHOSTTY_CLIPBOARD_WRITE_RESULT_SUCCESS };
    for (size_t i = 0; i < w->contents_len; i++) {
        const GhosttyClipboardContent *c = &w->contents[i];
        if (c->mime.len >= 10 && !memcmp(c->mime.ptr, "text/plain", 10)) { clipboard_copy((const char *)c->data.ptr, c->data.len); break; }
    }
    w->reply(w, &reply);
}

static GhosttyColorRgb rgb(uint32_t c) { return (GhosttyColorRgb){ c, c >> 8, c >> 16 }; }

static term *all;
static int waiting;
static int tell_sizes(void *unused);

static void restyle(term *t) {
    GhosttyColorRgb fg = rgb(look.fg), bg = rgb(look.bg), cursor = rgb(look.cursor), all[256];
    set(t, GHOSTTY_TERMINAL_OPT_COLOR_FOREGROUND, &fg);
    set(t, GHOSTTY_TERMINAL_OPT_COLOR_BACKGROUND, &bg);
    set(t, GHOSTTY_TERMINAL_OPT_COLOR_CURSOR, &cursor);
    ghostty_terminal_get(t->vt, GHOSTTY_TERMINAL_DATA_COLOR_PALETTE_DEFAULT, all);
    for (int i = 0; i < 16; i++) all[i] = rgb(look.ansi[i]);
    set(t, GHOSTTY_TERMINAL_OPT_COLOR_PALETTE, all);
}

void terms_restyle(void) {
    for (term *t = all; t; t = t->next) {
        restyle(t);
        t->cols = 0; // its cells may have another size
        if (t->changed) t->changed(t->panel);
    }
}

static int naming;
static int update_names(void *unused) {
    (void)unused;
    naming = 0;
    for (term *t = all; t; t = t->next) {
        char name[sizeof t->name];
        if (!t->owner && pty_name(t->shell, name, sizeof name) && strcmp(name, t->name)) { strcpy(t->name, name); t->renamed = 1; }
    }
    for (term *t = all; t;) { // `changed` may close some
        if (!t->renamed) { t = t->next; continue; }
        t->renamed = 0;
        t->changed(t->panel);
        t = all;
    }
    return 0;
}

static void destroy(term *t) {
    ghostty_selection_gesture_event_free(t->press);
    ghostty_selection_gesture_event_free(t->drag);
    ghostty_selection_gesture_event_free(t->release);
    ghostty_selection_gesture_event_free(t->tick);
    ghostty_selection_gesture_free(t->gesture, t->vt);
    ghostty_mouse_event_free(t->mouse);
    ghostty_mouse_encoder_free(t->mice);
    ghostty_key_event_free(t->key);
    ghostty_key_encoder_free(t->keys);
    ghostty_render_state_row_cells_free(t->cells);
    ghostty_render_state_row_iterator_free(t->rows);
    ghostty_render_state_free(t->frame);
    ghostty_terminal_free(t->vt);
    pthread_mutex_destroy(&t->lock);
    pthread_cond_destroy(&t->taken);
    free(t->in);
    free(t);
}

static int take(void *arg) { // main thread: show what came in
    term *t = arg;
    pthread_mutex_lock(&t->lock);
    char *s = t->in;
    size_t n = t->in_len;
    int closed = t->closed, ended = t->ended;
    t->in = NULL;
    t->in_len = t->in_cap = 0;
    t->scheduled = 0;
    pthread_cond_signal(&t->taken);
    pthread_mutex_unlock(&t->lock);
    if (closed) {
        free(s);
        if (ended) destroy(t); // the shell's last call was this one
        return 0;
    }
    static const char clear[] = "\x1b[H\x1b[2J\x1b[3J";
    int skip = n && t->keep && n >= sizeof clear - 1 && !memcmp(s, clear, sizeof clear - 1) ? sizeof clear - 1 : 0;
    if (n) { t->keep = 0; ghostty_terminal_vt_write(t->vt, (const uint8_t *)s + skip, n - skip); problems_output(t, s, n); }
    free(s);
    if (!naming) after(200, update_names);
    naming = 1;
    if (t->owner && ended && !t->told) {
        t->told = 1;
        t->over(t->owner, 0);
    }
    if (t->changed) t->changed(t->panel);
    return 0;
}

static void on_output(void *arg, const char *s, size_t n) { // the shell's thread
    term *t = arg;
    pthread_mutex_lock(&t->lock);
    while (n && t->in_len > 1 << 20 && !t->closed) pthread_cond_wait(&t->taken, &t->lock); // do not get ahead of the screen
    if (n) {
        if (t->in_len + n > t->in_cap) t->in = realloc(t->in, t->in_cap = (t->in_len + n) * 2);
        memcpy(t->in + t->in_len, s, n);
        t->in_len += n;
    } else t->ended = 1;
    int schedule = !t->scheduled;
    t->scheduled = 1;
    pthread_mutex_unlock(&t->lock);
    if (schedule) on_main_thread(take, t);
}

int term_ended(term *t) {
    if (t->owner) return 0;
    pthread_mutex_lock(&t->lock);
    int ended = t->ended && !t->in_len;
    pthread_mutex_unlock(&t->lock);
    return ended;
}

static term *make(int cols, int rows, void (*changed)(void *), void *panel) {
    term *t = calloc(1, sizeof *t);
    size_t lines = 10000, bytes = 64 << 20;
    t->cols = cols;
    t->rows_n = rows;
    t->changed = changed;
    t->panel = panel;
    strcpy(t->name, "shell");
    pthread_mutex_init(&t->lock, NULL);
    pthread_cond_init(&t->taken, NULL);
    if (ghostty_terminal_new(NULL, &t->vt, cols, rows) || ghostty_render_state_new(NULL, &t->frame) ||
        ghostty_render_state_row_iterator_new(NULL, &t->rows) || ghostty_render_state_row_cells_new(NULL, &t->cells) ||
        ghostty_key_encoder_new(NULL, &t->keys) || ghostty_key_event_new(NULL, &t->key) ||
        ghostty_mouse_encoder_new(NULL, &t->mice) || ghostty_mouse_event_new(NULL, &t->mouse) ||
        ghostty_selection_gesture_new(NULL, &t->gesture) ||
        ghostty_selection_gesture_event_new(NULL, &t->press, GHOSTTY_SELECTION_GESTURE_EVENT_TYPE_PRESS) ||
        ghostty_selection_gesture_event_new(NULL, &t->drag, GHOSTTY_SELECTION_GESTURE_EVENT_TYPE_DRAG) ||
        ghostty_selection_gesture_event_new(NULL, &t->release, GHOSTTY_SELECTION_GESTURE_EVENT_TYPE_RELEASE) ||
        ghostty_selection_gesture_event_new(NULL, &t->tick, GHOSTTY_SELECTION_GESTURE_EVENT_TYPE_AUTOSCROLL_TICK)) abort(); // out of memory
    set(t, GHOSTTY_TERMINAL_OPT_USERDATA, t);
    set(t, GHOSTTY_TERMINAL_OPT_WRITE_PTY, (const void *)on_write);
    set(t, GHOSTTY_TERMINAL_OPT_RENDER_HOLD, (const void *)on_hold);
    set(t, GHOSTTY_TERMINAL_OPT_CLIPBOARD_WRITE, (const void *)on_clipboard);
    set(t, GHOSTTY_TERMINAL_OPT_SCROLLBACK_MAX_LINES, &lines);
    set(t, GHOSTTY_TERMINAL_OPT_SCROLLBACK_MAX_BYTES, &bytes);
    restyle(t);
    return t;
}
static term *add(term *t) {
    t->next = all;
    all = t;
    term_resize(t, t->cols, t->rows_n);
    return t;
}

term *term_new(const char *dir, int cols, int rows, void (*changed)(void *), void *panel) {
    term *t = make(cols, rows, changed, panel);
    t->shell = pty_start(NULL, NULL, dir, cols, rows, on_output, t);
    if (!t->shell) { destroy(t); return NULL; }
    return add(t);
}

term *term_for(const char *name, void (*over)(void *, int), void *owner) {
    term *t = make(80, 12, NULL, NULL);
    snprintf(t->name, sizeof t->name, "%s", name);
    t->over = over;
    t->owner = owner;
    t->ended = t->told = 1;
    return add(t);
}

int term_run(term *t, char *const *argv, char *const *env, const char *dir) {
    if (t->shell) pty_close(t->shell);
    t->ended = t->told = 0;
    t->shell = pty_start(argv, env, dir, t->cols, t->rows_n, on_output, t);
    if (!t->shell) { t->ended = t->told = 1; return 0; }
    t->untold = 1; // the size of its cells
    if (!waiting) tell_sizes(NULL);
    return 1;
}
void term_stop(term *t) { if (t->shell && !t->told) pty_stop(t->shell); }

void term_print(term *t, const char *s) {
    ghostty_terminal_vt_write(t->vt, (const uint8_t *)s, strlen(s));
    if (t->changed) t->changed(t->panel);
}

void term_close(term *t) {
    if (t->owner) t->over(t->owner, 1);
    t->owner = NULL;
    term **at = &all;
    while (*at != t) at = &(*at)->next;
    *at = t->next;
    term_let_go(t);
    view_forget(t);
    problems_built(t);
    pthread_mutex_lock(&t->lock);
    t->closed = 1;
    // Whoever comes last frees it: us, or the `take` that is still to run.
    int last = t->ended && !t->scheduled;
    pthread_cond_signal(&t->taken);
    pthread_mutex_unlock(&t->lock);
    if (t->shell) pty_close(t->shell);
    if (last) destroy(t);
}

// Shells hear of a new size at most every 50 ms: when a second one comes while bash
// redraws its prompt, it prints the prompt again.
static int tell_sizes(void *unused) {
    (void)unused;
    waiting = 0;
    for (term *t = all; t; t = t->next) {
        if (!t->untold) continue;
        t->untold = 0;
        if (t->shell) pty_resize(t->shell, t->cols, t->rows_n, t->cols * look.cell_w, t->rows_n * look.cell_h);
        if (!waiting) after(50, tell_sizes);
        waiting = 1;
    }
    return 0;
}

void term_resize(term *t, int cols, int rows) {
    t->cols = cols;
    t->rows_n = rows;
    term_unselect(t);
    ghostty_terminal_resize(t->vt, cols, rows, look.cell_w, look.cell_h);
    t->untold = 1;
    GhosttyMouseEncoderSize size = { .size = sizeof size, .screen_width = cols * look.cell_w, .screen_height = rows * look.cell_h,
                                     .cell_width = look.cell_w, .cell_height = look.cell_h };
    ghostty_mouse_encoder_setopt(t->mice, GHOSTTY_MOUSE_ENCODER_OPT_SIZE, &size);
    if (!waiting) tell_sizes(NULL);
}

void term_send(term *t, const char *s, size_t n) { if (t->shell && n && !t->told) pty_write(t->shell, s, n); }

int term_mode(term *t, GhosttyMode mode) {
    GhosttyTerminalModeConfig c = { .mode = mode };
    return !ghostty_terminal_get(t->vt, GHOSTTY_TERMINAL_DATA_MODE, &c) && c.value;
}

static void scroll(term *t, GhosttyTerminalScrollViewportTag tag, GhosttyTerminalScrollViewportValue v) {
    ghostty_terminal_scroll_viewport(t->vt, (GhosttyTerminalScrollViewport){ .tag = tag, .value = v });
}
void term_scroll(term *t, int lines) { scroll(t, GHOSTTY_SCROLL_VIEWPORT_DELTA, (GhosttyTerminalScrollViewportValue){ .delta = lines }); }
void term_scroll_to(term *t, size_t row) { scroll(t, GHOSTTY_SCROLL_VIEWPORT_ROW, (GhosttyTerminalScrollViewportValue){ .row = row }); }
void term_to_bottom(term *t) { scroll(t, GHOSTTY_SCROLL_VIEWPORT_BOTTOM, (GhosttyTerminalScrollViewportValue){ 0 }); }

GhosttyTerminalScrollbar term_scrollbar(term *t) {
    GhosttyTerminalScrollbar b = { 0 };
    ghostty_terminal_get(t->vt, GHOSTTY_TERMINAL_DATA_SCROLLBAR, &b);
    return b;
}
