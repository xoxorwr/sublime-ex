// Side bar search.
//   search.c          state, messages, results
//   search_run.c      runs a search, takes in the results
//   search_replace.c  replaces in files
//   search_tree.c     visible rows: list or tree, collapsing, selection
//   search_input.c    keyboard editing
//   search_view.c     layout and clicks; draws with search_fields.c, search_rows.c
#pragma once
#include "project.h"
#include "results.h"
#include "sidebar.h"
#include <pthread.h>

enum { ROW_H = 22, F_LIST = NFIELDS }; // F_LIST: focus is on the results

typedef struct { char s[256]; int len, caret, anchor; } field; // selection: anchor to caret
enum { N_DIR, N_FILE, N_HIT };
typedef struct {
    int kind, depth, index, end, count, open; // index: file or hit; folders: files index..end
    int from, to, added;                 // match in label, length of its replacement after it
    char *label, *note, *key;            // note: dimmed folder in list mode; key: path
    char *fit; double fit_w;             // label shortened to a width
} node;

typedef struct {
    pthread_mutex_t lock; // guards r, gen, done, stopped, status
    field f[NFIELDS];
    int opts[NOPTS];
    int focus;            // field index, F_LIST or -1
    int details, replacing, tree;
    int gen, done;        // number of the newest search, and of the finished one
    int stopped;          // hit the limit
    int dirty;            // rows need rebuilding
    int keep;             // searching again after a replace: keep place and dismissals
    int any_open;         // some row can be collapsed
    char status[160], undo[80]; // undo: what can be undone
    results r;
    node *rows; int nrows, sel;
    double scroll, view_h;
} search_state;
extern search_state find;
extern void *active_win; // last window that got a click or key

// search.c
void find_start(void);
void find_again(void);               // same, but keep the place in the list
void find_clear(void);
void find_toggle(int option);
void find_in_editor(void);
void find_open_hit(int h, int preview);
void find_count(void);               // status line; lock held
void find_dismiss(hit *h);           // lock held
int find_dismissed(const char *path, const char *text, int from); // lock held
request request_now(void);
void search_message(char *msg); // called on the socket thread
void search_repaint(void);      // these two from any thread
void search_restart(void);

// search_run.c
void run_search(void);
void search_project(int gen, project proj); // the plugin's answer; takes over proj

// search_replace.c
void find_replace_all(void);                   // these two ask for confirmation
void find_replace_files(int from, int end);
void find_replace_hit(int h);
void replace_confirmed(int gen, project proj); // takes over proj
char *replace_apply(const char *data, size_t len, const results *r, const file *f, char **with, size_t *out_len);

// search_tree.c
void rows_build(void);
void rows_toggle(int i);
void rows_collapse_all(void);
void rows_activate(int i, int for_good); // open: preview, or for good
void rows_dismiss(int i);
void rows_replace(int i);
void rows_step_out(void); // close a row, or go to the one that holds it
void rows_select(int dir);
void rows_scroll_to(double y);
void rows_forget_folders(void);

// search_input.c
int search_key(event *e); // -1: not ours, 0: ours but make text of it, 1: done
void field_insert(field *f, const char *s, int n);
void field_select_all(field *f);
void field_set(field *f, const char *s);
static inline int sel_from(field *f) { return f->anchor < f->caret ? f->anchor : f->caret; }
static inline int sel_to(field *f) { return f->anchor > f->caret ? f->anchor : f->caret; }
void search_focus(void);
int search_has_focus(void);
int search_blur(void);    // returns whether it had focus

// search_view.c
void search_draw(sidebar *s, void *ctx, double width, double height);
void search_click(double x, double y, uint32_t mods);
int search_drag(double x); // selecting with the mouse; returns whether anything changed
void search_release(void);
void search_wheel(event *e);
