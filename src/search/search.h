// Side bar search.
//   search.c          state, messages, results
//   search_run.c      runs a search, takes in the results
//   search_replace.c  replaces in files
//   search_tree.c     visible rows: list or tree, collapsing, selection; for the References tab too
//   search_input.c    keys, history
//   search_view.c     layout and clicks; draws with search_rows.c
//   references.c      the References tab
#pragma once
#include "field.h"
#include "project.h"
#include "results.h"
#include "tree.h"

enum { F_LIST = NFIELDS }; // F_LIST: focus is on the results

typedef struct {
    tree t;               // its lock guards gen, done, stopped, status too
    field f[NFIELDS];
    int opts[NOPTS];
    int focus;            // field index, F_LIST or -1
    int details, replacing;
    int gen, done;        // number of the newest search, and of the finished one
    int stopped;          // hit the limit
    int keep;             // searching again after a replace: keep place and dismissals
    char status[160], undo[80]; // undo: what can be undone
} search_state;
extern search_state find;
extern void *active_win; // last window that got a click or key

// search.c
void find_start(void);
void find_again(void);               // same, but keep the place in the list
void find_clear(void);
void find_toggle(int option);
void find_in_editor(void);
void find_count(void);               // status line; lock held
void find_dismiss(int row);
int find_dismissed(const char *path, const char *text, int from); // lock held
request request_now(void);
void search_message(char *msg); // called on the socket thread
void search_repaint(void);      // these two from any thread
void search_restart(void);

// search_run.c
void run_search(void);
void search_project(int gen, project proj); // the plugin's answer; takes over proj

// search_replace.c
void find_replace_all(void);                   // asks for confirmation
void find_replace_row(int i);
void replace_confirmed(int gen, project proj); // takes over proj
char *replace_apply(arena *a, const char *data, size_t len, const results *r, const file *f, char **with, size_t *out_len);

// search_input.c
int search_key(event *e); // -1: not ours, 0: ours but make text of it, 1: done
void find_type(int i, const char *s); // into a field, over its selection
void find_keep(void);                 // remember what the fields hold
int find_browse(int i, int dir);      // through what they held before
void search_focus(void);
int search_has_focus(void);
int search_is_browsing(void); // is it the list of results
int search_blur(void);    // returns whether it had focus

// search_view.c
extern ui_state search_ui;
void search_draw(sidebar *s, void *ctx, double width, double height);
void search_click(double x, double y, uint32_t mods);
void search_wheel(event *e);
