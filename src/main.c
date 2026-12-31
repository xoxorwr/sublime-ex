// UI mod for Sublime Text, loaded into it. Connects the parts to its windows.
#include "code.h"
#include "drag.h"
#include "keys.h"
#include "os.h"
#include "references.h"
#include "panes.h"
#include "problems.h"
#include "run.h"
#include "search.h"
#include "settings.h"
#include "sidebar.h"
#include "sticky.h"
#include "term.h"
#include "widget.h"

static int over_panel(void *win, void *pane, double x, double y, rect *out) {
    return tab_in_front(pane) && panel_landing(win, x, y, out);
}

static void on_message(char *msg) { if (!panel_message(msg) && !run_message(msg) && !problems_message(msg) && !widget_message(msg) && !code_message(msg) && !references_message(msg) && !settings_message(msg) && !sticky_message(msg)) search_message(msg); }

static void on_draw(void *win, void *ctx) {
    static int done;
    if (!active_win) active_win = win;
    if (!done++) {
        ipc_listen(on_message);
        if (getenv("STMOD_TEST")) fprintf(stderr, "[stmod] renderer=%s\n", ctx_name(ctx));
    }
    run_in(win);
    drag_draw(win, ctx);
    code_draw(win, ctx);
    sidebar_draw_tip(win, ctx);
    arena_empty(&scratch);
}

static int on_event(void *win, event *e) {
    int type = event_type(e);
    if (type == EV_KEY || type == EV_BUTTON) active_win = win;
    if (type == EV_CLOSED && active_win == win) active_win = NULL;
    if (type == EV_CLOSED) panes_forget(win);
    view_watch(e);
    int input = type == EV_KEY || type == EV_TEXT || type == EV_BUTTON;
    if (input) keys_check(win);
    int ours = code_event(win, e);
    if (ours < 0) ours = panel_event(win, e);
    if (ours < 0) ours = widget_event(win, e);
    if (ours < 0) ours = sticky_event(win, e);
    if (ours < 0) ours = tab_event(win, e);
    if (ours < 0) ours = sidebar_event(win, e);
    if (type == EV_CLOSED) { run_closed(win); problems_closed(win); references_closed(win); }
    if (input) keys_settle(win); // before Sublime gets it
    return ours >= 0 ? ours : drag_event(win, e);
}

__attribute__((constructor)) static void init(void) {
    if (!host_attach()) return;
    ipc_init();
    drag_extra = (drag_place){ over_panel, tab_dock };
    if (panes_install() || sidebar_install() || panel_install() || tab_install() || widget_install() || code_install() || sticky_install() || host_hook_windows((window_hooks){ on_draw, on_event })) perror("[stmod] hooks");
}
