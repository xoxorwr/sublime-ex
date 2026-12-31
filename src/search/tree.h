// What was found, as rows: by folder and file, or a list of files. The Search and the References tab each have one.
#pragma once
#include "hashes.h"
#include "results.h"
#include "sidebar.h"
#include <pthread.h>

enum { N_DIR, N_FILE, N_HIT };
typedef struct {
    int kind, depth, index, end, count, open; // index: file or hit; folders: files index..end
    int from, to, added;                 // match in label, length of its replacement after it
    char *label, *note, *key;            // note: dimmed folder in list mode; key: path
    char *fit; double fit_w;             // label shortened to a width
} node;

typedef struct tree tree;
struct tree {
    pthread_mutex_t lock; // guards r
    results r;
    arena mem;            // of the rows
    node *rows; int nrows, sel;
    int flat;             // files without their folders
    int dirty;            // rows need rebuilding
    int any_open;         // some row can be collapsed
    int action;           // the row whose buttons are showing
    double scroll, view_h;
    double clicked; int clicked_row;
    hashes closed;        // folders and files, by path; kept when the results change
    char *(*becomes)(tree *t, const hit *h); // what a match is replaced with, in scratch, or NULL
    void (*dismissing)(tree *t, const hit *h); // or NULL
    const char *dismiss;  // what that button says
    int replace;          // rows have a button for it
};

enum { A_TREE = 900, A_COLLAPSE, A_ROW_REPLACE, A_ROW_DISMISS, A_ROW = 1000 };

// search_tree.c
void rows_build(tree *t);
void rows_collapse_all(tree *t);
int rows_activate(tree *t, int i, int for_good); // open: preview, or for good. Returns whether it did that for good
int rows_click(tree *t, int id);                 // the same, for an area
int rows_key(tree *t, uint32_t key);             // moves the selection; 0: not a key for that
void rows_dismiss(tree *t, int i);
void rows_scroll_to(tree *t, double y);
void rows_forget_folders(tree *t);
int rows_left(tree *t, int *files);              // how many matches; lock held
node *rows_lock(tree *t, int i);                 // takes the lock; NULL if the rows are not up to date

// search_rows.c
void rows_draw(void *ctx, sidebar *s, tree *t, double y, double width, double height);
void rows_actions(void *ctx, sidebar *s, tree *t, double right, double y); // buttons to view as list, and to collapse
int rows_act(tree *t, int id);                   // these; 0: not one of them
