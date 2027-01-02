// The Run tab: builds, runs and debugs the targets of the project, several at once.
//   dap.c       the connection to a debugger
//   session.c   one program: its build, its debugger, and where it is paused
//   dlang.c     names of D functions
//   run.c       targets, breakpoints, all sessions, and messages with the plugin
//   run_view.c  the panel
//   run_input.c typing in it: watched expressions, conditions
#pragma once
#include "arena.h"
#include "dap.h"
#include "field.h"
#include "hashes.h"
#include "rows.h"
#include "sidebar.h"
#include "term.h"
#include "ui.h"

typedef struct {
    const char *name, *cmd, *dir;
    const char *build, *build_dir; // what comes first, "" if nothing
    char **debugger;     // its program and arguments
    const char *launch;  // JSON without the braces: what it is to start
    char **start; int nstart; // names of the targets that this one stands for
    const char *program; // that gets debugged
    const char *problem; // why it cannot be debugged
} target;
typedef struct { const char *path; int line, on; const char *condition; } breakpoint;
typedef struct {
    arena mem;           // of all this; replaced as a whole
    target *targets; int ntargets;
    breakpoint *points; int npoints;
    const char *file;    // that defines the targets, "" if there is none
    const char *problem; // in that file
} setup;

typedef struct { int id, line; const char *name, *path; } frame; // path: "" if there is no source for it
typedef struct { int id; const char *name; } thread;
typedef struct var {
    struct var *next, *kids;
    const char *name, *value, *type;
    double ref;     // of its parts, 0 if it has none; may need more than an int
    int asked, open, plain; // plain: a group shown without its title
    int twice;      // another one next to it has the same name
    const char *was; // its value before the last step, if that changed it
    int recent;      // the step before changed it
    uint64_t path;  // the same variable at each stop
} var;

// Where a program is paused. thread: the id of the one whose frames these are; frame: the one that is looked at.
typedef struct {
    arena mem;
    thread *threads; int nthreads, thread;
    frame *frames; int nframes, frame;
    const char *reason;
    const char *returned;    // the function that the last step left, or NULL
    var *vars, *watched;
} stop;

typedef struct { double id; uint64_t point; } placed;
enum { S_ENDED, S_BUILDING, S_STARTING, S_RUNNING, S_PAUSED };
typedef struct workspace workspace;
typedef struct session {
    struct session *next;
    workspace *in;    // its window
    arena mem;               // this itself
    target t; arena target_mem;
    char name[64];           // "client", "client 2"
    int debug, only_build, state, status; // status: what it returned
    int stopping, again;     // 1: asked to end, -1: ending by itself; and to start once more then
    double give_up;          // when to end its debugger, 0: never
    int building, waiting;   // waiting: for the plugin to save files
    term *term;
    dap *dap;
    int ready;               // it takes breakpoints
    int thread, stops;       // stops: counts them, to tell late replies
    int stepping;            // it goes on, but may well stop at once: still counts as paused
    int step;                // it went on with a step, not with continue
    double since, went;      // when it got in this state, and when it was last told to go on
    stop at, last;           // last: the one before, shown until all of `at` is known
    int whole, hidden;       // all of it is; hidden: too old to show
    int compare, same_call;  // the last stop was one step ago; and in the same call
    var *vars, *watched, **asked; int nasked, pending; // what comes for `at`; asked: whose value or parts; pending: replies
    var *hovered; int hover_view; // what is under the mouse, in which view
    hashes opened;           // variables whose parts are shown
    hashes lost;             // breakpoints it has no code for
    placed *placed; int nplaced; // its numbers for them; in the memory of lost
} session;

// session.c
session *session_new(const char *name, workspace *w); // ended; NULL: no room
enum { HOW_RUN, HOW_DEBUG, HOW_BUILD }; // build: and no more
void session_aim(session *s, const target *t, int how);
void session_start(session *s); // when it has ended
void session_saved(workspace *w); // the files are
void session_stop(session *s);
void session_restart(session *s);
void session_go(session *s, const char *how); // a DAP command: continue, next, stepIn, stepOut, pause
void session_thread(session *s, int id);
void session_frame(session *s, int i);
void session_open(session *s, var *v); // show or hide its parts
const stop *session_shown(const session *s); // empty if there is nothing to show
int session_live(const session *s); // it is paused there, so that one can look around
void session_watch(session *s); // look at the watched expressions again
void session_hover(session *s, const char *what, int view); // the answer goes to the plugin
int session_lost(session *s, const breakpoint *p);
void session_breakpoints(session *s, const char *path); // tell it about those in a file; NULL: in all

// A window: each has a project of its own, with its breakpoints and programs.
enum { MAX_WATCHES = 32 };
struct workspace {
    struct workspace *next;
    void *win;               // NULL once it is closed; then free for another one
    int id;                  // the plugin's number for it, 0 until it is known
    setup p; char *told;     // told: what p was read from
    session *chosen;         // the one the buttons are for; NULL if none is running
    char last[64]; int last_debug; // target that was started last
    char watches[MAX_WATCHES][256]; int nwatches;
    ui_state ui;
    struct { int what; void *p; int n; } clicks[UI_AREAS]; int nclicks; // by number of the area
    scroller at;
    int targets_folded, frames_folded, hidden_open, chosen_folded; // hidden: functions without source; chosen: those around the chosen one
};

// run.c
extern session *sessions; // of all windows
extern workspace *workspaces;
workspace *run_in(void *win);  // made when first asked for
void *run_window(int id);      // by the plugin's number, NULL if it is not known
void run_closed(void *win);    // after its terminals are
void run_target(workspace *w, const target *t, int debug);
void run_build(workspace *w, const target *t); // only what it builds first
void run_do(workspace *w, const char *what); // continue, pause, next, stepIn, stepOut, restart, stop
void run_choose(workspace *w, session *s);
void run_changed(void);        // draw it again, and forget what could be clicked
void run_marks(workspace *w, int show); // tell the editor where the sessions are; show: open the file of the chosen one
void run_paused(session *s);
void run_over(session *s);     // it ended
void run_gone(session *s);     // and its terminal is closed: free it
int run_message(char *msg);    // on the socket thread; whether it was ours

// dlang.c
const char *dlang_name(arena *a, const char *s); // readable, if s is the raw name of a D function; else s

// run_view.c
void run_draw(sidebar *s, void *ctx, double width, double height);
void run_click(void *win, double x, double y, mouse_event m);

// run_input.c
enum { T_NOTHING = 0, T_WATCH, T_CONDITION };
typedef struct { workspace *in; int what, watch, line; char path[4096]; field f; } typing;
extern typing run_typing;
void run_type(workspace *w, int what, int watch, const breakpoint *p); // p: for T_CONDITION
int run_key(event *e); // like search_key
int run_blur(void);
int run_is_on(void *win); // whether something runs
void run_unwatch(workspace *w, int i);
