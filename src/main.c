// UI mod for Sublime Text, loaded into it. Connects the parts to its windows.
#include "drag.h"
#include "os.h"
#include "panes.h"
#include "search.h"

static void on_draw(void *win, void *ctx) {
    static int done;
    if (!active_win) active_win = win;
    if (!done++) {
        ipc_listen(search_message);
        if (getenv("STMOD_TEST")) fprintf(stderr, "[stmod] renderer=%s\n", ctx_name(ctx));
    }
    drag_draw(win, ctx);
}

static int on_event(void *win, event *e) {
    int type = event_type(e);
    if (type == EV_KEY || type == EV_BUTTON) active_win = win;
    if (type == EV_CLOSED && active_win == win) active_win = NULL;
    int ours = sidebar_event(win, e);
    return ours >= 0 ? ours : drag_event(win, e);
}

__attribute__((constructor)) static void init(void) {
    if (!host_attach()) return;
    ipc_init();
    if (panes_install() || sidebar_install() || host_hook_windows((window_hooks){ on_draw, on_event })) perror("[stmod] hooks");
}
