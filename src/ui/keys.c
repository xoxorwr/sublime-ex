#include "keys.h"
#include "references.h"
#include "search.h"
#include "sidebar.h"
#include "sublime.h"
#include "term.h"

static void *field_win; // the window whose side bar field has them

static int wanted(void *win) { return panel_has_focus(win) || (sidebar_has_focus() && field_win == win); }

void keys_check(void *win) {
    if (sidebar_has_focus() && (field_win != win || !side_bar_shown(win))) { sidebar_blur(); sidebar_repaint_all(); }
    if (focus_is_ours(win) || !wanted(win)) return;
    if (!panel_is_docking(win)) panel_blur(win);
    // A file shown while going through the results, or by the debugger, takes the focus but not the keys.
    int shown = is_sheet_text(host_focus(win)) && (search_is_browsing() || !search_has_focus()) && !references_is_typing();
    if (sidebar_has_focus() && !shown) { sidebar_blur(); sidebar_repaint_all(); }
}

void keys_free(void *win) { if (win && !wanted(win) && focus_is_ours(win)) focus_return(win); }

void keys_settle(void *win) {
    if (!win) return;
    if (sidebar_has_focus()) field_win = win;
    if (wanted(win)) { if (!focus_is_ours(win)) focus_take(win); }
    else keys_free(win);
}
