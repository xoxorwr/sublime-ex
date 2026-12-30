// Runs a search and adds what it finds to the results.
#include "filters.h"
#include "git.h"
#include "os.h"
#include "search.h"

enum { MAX_MATCHES = 5000 };
typedef struct { request req; project proj; int count; double shown; } job;
static search_job *running; // main thread only
static job *running_job;
static int waiting; // timers

static void job_free(job *j) { project_free(&j->proj); free(j); }

static void stop(void) {
    if (!running) return;
    host_search_cancel(running);
    job_free(running_job);
    running = NULL;
}

static int ask(void *unused) {
    (void)unused;
    if (--waiting) return 0; // another key came
    if (!find.f[F_QUERY].len) return 0;
    char msg[40];
    if (!ipc_send(msg, snprintf(msg, sizeof msg, "project %d %d", find.gen, find.opts[O_IGNORE]))) {
        snprintf(find.status, sizeof find.status, "stmod plugin is not running");
        search_repaint();
    }
    return 0;
}

void run_search(void) {
    stop();
    waiting++;
    after(120, ask); // wait for typing to pause
}

static void drop(void) { // lock held
    results_free(&find.r);
    find.dirty = 1;
    if (find.keep) return;
    find.scroll = 0;
    find.sel = -1;
}

static int found(void *data, const found_line *l) {
    job *j = data;
    results *r = &find.r;
    pthread_mutex_lock(&find.lock);
    if (!j->count) drop(); // the old results stay visible until now
    results_line(r, l->path, l->number, l->text);
    file *f = &r->files[r->nfiles - 1];
    if (!f->rel) f->rel = project_relative(&j->proj, f->path);
    for (int i = 0; i < l->nmatches && j->count < MAX_MATCHES; i++, j->count++) {
        found_match *m = &l->matches[i];
        hit *h = results_hit(r, m->from, m->to, m->col, m->cut, m->with);
        h->gone = find_dismissed(f->path, l->text, h->from);
        f->left -= h->gone;
    }
    find.dirty = 1;
    pthread_mutex_unlock(&find.lock);
    if (now() - j->shown > 0.05) { j->shown = now(); search_repaint(); }
    return j->count < MAX_MATCHES;
}

static void *mark(void *gen) {
    git_mark((intptr_t)gen);
    search_repaint();
    return NULL;
}

static void finish(job *j, const char *problem, int stopped) {
    pthread_mutex_lock(&find.lock);
    if (!j->count) drop();
    find.stopped = stopped;
    find.done = j->req.gen;
    if (problem) snprintf(find.status, sizeof find.status, "%s", problem);
    else find_count();
    pthread_mutex_unlock(&find.lock);
    search_repaint();
    if (j->count) start_thread(mark, (void *)(intptr_t)j->req.gen);
    job_free(j);
}

static void done(void *data, const char *problem, int stopped) {
    running = NULL;
    finish(data, problem, stopped);
}

static void begin(job *j) {
    const request *q = &j->req;
    const project *p = &j->proj;
    int open = q->opts[O_OPEN_ONLY];
    filters in = { 0 }, out = { 0 }, folders = { 0 };
    filters_add(&in, q->f[F_INCLUDE], p->folders, p->nfolders, 1);
    filters_add(&out, q->f[F_EXCLUDE], p->folders, p->nfolders, 1);
    filters_add(&folders, q->f[F_EXCLUDE], p->folders, p->nfolders, 0); // no need to look inside
    for (int i = 0; i < p->nskip_files; i++) filters_copy(&out, p->skip_files[i]);
    for (int i = 0; i < p->nskip_folders; i++) filters_copy(&folders, p->skip_folders[i]);
    unsaved_file *unsaved = calloc(p->nmodified + 1, sizeof *unsaved);
    int n = 0;
    for (int i = 0; i < p->nmodified; i++) {
        size_t len;
        char *text = p->unsaved[i] ? file_read(p->unsaved[i], &len) : NULL;
        if (p->unsaved[i]) remove(p->unsaved[i]);
        if (text) unsaved[n++] = (unsaved_file){ p->modified[i], text };
    }
    search_query s = {
        .query = q->f[F_QUERY], .replace = *q->f[F_REPLACE] ? q->f[F_REPLACE] : NULL,
        .regex = q->opts[O_REGEX], .match_case = q->opts[O_CASE], .word = q->opts[O_WORD], .gitignore = q->opts[O_IGNORE],
        .folders = p->folders, .nfolders = open ? 0 : p->nfolders, .files = p->open, .nfiles = open ? p->nopen : 0,
        .include = in.list, .ninclude = in.n, .exclude = out.list, .nexclude = out.n,
        .skip_folders = folders.list, .nskip_folders = folders.n, .unsaved = unsaved, .nunsaved = n,
    };
    if (s.nfolders + s.nfiles) {
        running_job = j;
        running = host_search(&s, (search_calls){ found, done }, j);
    } else finish(j, open ? "No open files" : "Open a folder to search", 0);
    for (int i = 0; i < n; i++) free((char *)unsaved[i].text);
    free(unsaved);
    filters_free(&in); filters_free(&out); filters_free(&folders);
}

static int do_begin(void *arg) {
    job *j = arg;
    for (int i = 0; i < j->proj.nmodified; i++) // the text of unsaved files, only for us
        if (j->proj.unsaved[i] && j->req.gen != find.gen) remove(j->proj.unsaved[i]);
    if (j->req.gen != find.gen) { job_free(j); return 0; }
    stop();
    j->req = request_now();
    begin(j);
    return 0;
}

void search_project(int gen, project proj) {
    job *j = calloc(1, sizeof *j);
    j->req.gen = gen;
    j->proj = proj;
    on_main_thread(do_begin, j);
}
