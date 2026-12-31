// Linux: the loaded program, and GTK for the clipboard, timers and redrawing.
// GTK is already in the process, so look its functions up instead of linking to it.
#define _GNU_SOURCE
#include "os.h"
#include <dlfcn.h>
#include <link.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

int os_is_program(const char *name) {
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) return 0;
    exe[n] = 0;
    const char *slash = strrchr(exe, '/');
    return slash && !strcmp(slash + 1, name);
}

int os_process_dir(int pid, char *out, size_t size) {
    char path[40];
    snprintf(path, sizeof path, "/proc/%d/cwd", pid);
    ssize_t n = readlink(path, out, size - 1);
    out[n > 0 ? n : 0] = 0;
    return n > 0;
}

int os_process_name(int pid, char *out, size_t size) {
    char path[40];
    snprintf(path, sizeof path, "/proc/%d/comm", pid);
    FILE *f = fopen(path, "re");
    if (!f) return 0;
    if (!fgets(out, size, f)) *out = 0;
    fclose(f);
    out[strcspn(out, "\n")] = 0;
    return *out != 0;
}

typedef struct { uintptr_t base; size_t size; } image;
static int first_image(struct dl_phdr_info *i, size_t size, void *out) {
    (void)size;
    image *m = out;
    m->base = i->dlpi_addr; // the first entry is the executable
    for (int k = 0; k < i->dlpi_phnum; k++)
        if (i->dlpi_phdr[k].p_type == PT_LOAD) m->size = i->dlpi_phdr[k].p_vaddr + i->dlpi_phdr[k].p_memsz;
    return 1;
}

uintptr_t os_image(size_t *size) {
    image m = { 0 };
    dl_iterate_phdr(first_image, &m);
    *size = m.size;
    return m.base;
}

int os_patch(void **slot, void *fn) {
    long pg = sysconf(_SC_PAGESIZE);
    void *page = (void *)((uintptr_t)slot & -pg);
    if (mprotect(page, pg, PROT_READ | PROT_WRITE)) return -1;
    *slot = fn;
    return mprotect(page, pg, PROT_READ);
}

static void *gtk(const char *symbol) { // also finds what GTK depends on
    static void *lib;
    if (!lib) lib = dlopen("libgtk-3.so.0", RTLD_LAZY | RTLD_NOLOAD);
    return lib ? dlsym(lib, symbol) : NULL;
}

void on_main_thread(int (*fn)(void *), void *arg) {
    static void (*idle_add)(int (*)(void *), void *);
    if (!idle_add) *(void **)&idle_add = gtk("g_idle_add");
    if (idle_add) idle_add(fn, arg);
}

void after(int ms, int (*fn)(void *)) {
    static void (*timeout_add)(unsigned, int (*)(void *), void *);
    if (!timeout_add) *(void **)&timeout_add = gtk("g_timeout_add");
    if (timeout_add) timeout_add(ms, fn, NULL);
}

int os_has_focus(void *widget) {
    static int (*active)(void *);
    static void *(*top)(void *);
    if (!active) { *(void **)&top = gtk("gtk_widget_get_toplevel"); *(void **)&active = gtk("gtk_window_is_active"); }
    return top && active && top(widget) && active(top(widget));
}

void os_redraw(void *widget) {
    static void (*queue_draw)(void *);
    if (!queue_draw) *(void **)&queue_draw = gtk("gtk_widget_queue_draw");
    if (queue_draw) queue_draw(widget);
}

void os_redraw_area(void *widget, int x, int y, int w, int h) {
    static void (*queue_draw)(void *, int, int, int, int);
    if (!queue_draw) *(void **)&queue_draw = gtk("gtk_widget_queue_draw_area");
    if (queue_draw) queue_draw(widget, x, y, w, h);
}

void os_cursor(void *widget, const char *name) {
    static void *(*window_of)(void *), *(*get)(void *), *(*from_name)(void *, const char *), *(*display_of)(void *), *(*ref)(void *);
    static void (*set)(void *, void *), (*unref)(void *);
    static struct { const char *name; void *cursor; } made[4];
    static void *shown, *before; // ours, and Sublime's that it replaced
    if (!name && !shown) return;
    if (!unref) {
        *(void **)&window_of = gtk("gtk_widget_get_window");
        *(void **)&get = gtk("gdk_window_get_cursor");
        *(void **)&from_name = gtk("gdk_cursor_new_from_name");
        *(void **)&display_of = gtk("gdk_window_get_display");
        *(void **)&ref = gtk("g_object_ref");
        *(void **)&set = gtk("gdk_window_set_cursor");
        *(void **)&unref = gtk("g_object_unref");
    }
    void *w = window_of && get && from_name && display_of && ref && set && unref ? window_of(widget) : NULL;
    if (!w) return;
    void *now = get(w), *ours = NULL;
    for (int i = 0; name && !ours && i < 4; i++) {
        if (!made[i].name) { made[i].name = name; made[i].cursor = from_name(display_of(w), name); }
        if (!strcmp(made[i].name, name)) ours = made[i].cursor;
    }
    if (ours && now != ours) {
        if (!shown || now != shown) {
            if (before) unref(before);
            before = now ? ref(now) : NULL;
        }
        set(w, ours);
        shown = ours;
    } else if (!name) {
        if (now == shown) set(w, before);
        shown = NULL;
    }
}

typedef void received(void *clipboard, const char *text, void *data);
static void (*set_text)(void *, const char *, int);
static void (*request_text)(void *, received *, void *);

static void *clipboard(void) {
    static void *board;
    if (board) return board;
    void *(*intern)(const char *, int);
    void *(*get)(void *);
    *(void **)&intern = gtk("gdk_atom_intern");
    *(void **)&get = gtk("gtk_clipboard_get");
    *(void **)&set_text = gtk("gtk_clipboard_set_text");
    *(void **)&request_text = gtk("gtk_clipboard_request_text");
    if (intern && get && set_text && request_text) board = get(intern("CLIPBOARD", 0));
    return board;
}

void clipboard_copy(const char *s, int n) {
    void *board = clipboard();
    if (board) set_text(board, s, n);
}

static void on_text(void *board, const char *text, void *data) {
    (void)board;
    (*(void (**)(const char *))data)(text);
}

void clipboard_paste(void (*done)(const char *text)) {
    static void (*callback)(const char *);
    void *board = clipboard();
    callback = done;
    if (board) request_text(board, on_text, &callback);
}
