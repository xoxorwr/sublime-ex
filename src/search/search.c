#include "search.h"
#include "keys.h"
#include "git.h"
#include "hashes.h"
#include "os.h"
#include "str.h"
#include "undo.h"

search_state find = {
    .lock = PTHREAD_MUTEX_INITIALIZER, .sel = -1, .focus = -1, .tree = 1, .opts = { [O_IGNORE] = 1 },
};
void *active_win;

request request_now(void) {
    request q = { .gen = find.gen };
    memcpy(q.opts, find.opts, sizeof q.opts);
    for (int i = 0; i < NFIELDS; i++) memcpy(q.f[i], find.f[i].s, sizeof q.f[i]);
    return q;
}

static hashes dismissed; // matches, to hide them again when a replace refreshes the list

static uint64_t match_hash(const char *path, const char *text, int from) { return hash_text(hash_text(hash_bytes(0, &from, sizeof from), path), text); }
int find_dismissed(const char *path, const char *text, int from) { return dismissed.n && hashes_have(&dismissed, match_hash(path, text, from)); }

void find_dismiss(hit *h) {
    if (h->gone) return;
    file *f = &find.r.files[h->file];
    hashes_put(&dismissed, match_hash(f->path, find.r.lines[h->src].text, h->from), 1);
    h->gone = 1;
    f->left--;
}

void find_count(void) {
    int n = 0, files = 0;
    for (int i = 0; i < find.r.nfiles; i++) { n += find.r.files[i].left; files += find.r.files[i].left > 0; }
    if (!n) snprintf(find.status, sizeof find.status, "No results");
    else snprintf(find.status, sizeof find.status, "%d%s result%s in %d file%s", n, find.stopped ? "+" : "", n == 1 ? "" : "s", files, files == 1 ? "" : "s");
}

void find_start(void) {
    pthread_mutex_lock(&find.lock);
    find.gen++;
    find.keep = dismissed.n = 0;
    git_cancel();
    if (!find.f[F_QUERY].len) {
        results_free(&find.r);
        find.dirty = 1;
        find.status[0] = 0;
    }
    pthread_mutex_unlock(&find.lock);
    run_search();
}

void find_again(void) {
    int n = dismissed.n;
    find_start();
    pthread_mutex_lock(&find.lock); // the plugin's answer cannot get ahead of this
    find.keep = 1;
    dismissed.n = n;
    pthread_mutex_unlock(&find.lock);
}

void find_toggle(int o) {
    find.opts[o] ^= 1;
    if (o == O_KEEP_CASE) find.dirty = 1;
    else find_start();
}

void find_clear(void) {
    for (int i = 0; i < NFIELDS; i++) memset(&find.f[i], 0, sizeof find.f[i]);
    rows_forget_folders();
    find_start();
}

void find_open_hit(int h, int preview) {
    pthread_mutex_lock(&find.lock);
    if (h >= 0 && h < find.r.nhits)
        ipc_send("open %d %d %d %s", preview, find.r.hits[h].line, find.r.hits[h].col, find.r.files[find.r.hits[h].file].path);
    pthread_mutex_unlock(&find.lock);
}

// The list can be long, so it goes through a file.
void find_in_editor(void) {
    char path[200];
    pthread_mutex_lock(&find.lock);
    FILE *out = find.r.nhits ? temp_file(path, sizeof path) : NULL;
    if (out) {
        fprintf(out, "Search results for \"%s\"\n", find.f[F_QUERY].s);
        for (int i = 0, src = -1, in = -1; i < find.r.nhits; i++) {
            hit *h = &find.r.hits[i];
            if (h->gone) continue;
            if (h->file != in) fprintf(out, "\n%s:\n", find.r.files[in = h->file].path);
            const char *text = find.r.lines[h->src].text;
            if (h->src != src) fprintf(out, "%5d: %.*s\n", h->line, (int)strcspn(text, "\r"), text);
            src = h->src;
        }
        fclose(out);
        if (!ipc_send("editor %s\n%s", path, find.f[F_QUERY].s)) remove(path);
    }
    pthread_mutex_unlock(&find.lock);
}

static int do_repaint(void *unused) { (void)unused; sidebar_repaint_all(); return 0; }
static int do_show(void *str) { // with the text to look for, if any
    sidebar_show_mode(active_win, MODE_SEARCH);
    if (*(char *)str) {
        field_select_all(&find.f[F_QUERY]);
        find_type(F_QUERY, str);
    }
    search_focus();
    keys_settle(active_win);
    return do_repaint(NULL);
}
static int do_restart(void *unused) { find_again(); return do_repaint(unused); }

void search_repaint(void) { on_main_thread(do_repaint, NULL); }
void search_restart(void) { on_main_thread(do_restart, NULL); }

// "F" or "F text": show and focus. "C accent match red green yellow select": scheme colors, as rrggbb. "W gen",
// then lines with the project: search there. "Y gen", then the same: go ahead with that
// replace (-1: undo).
void search_message(char *m) {
    int gen;
    char *lines = strchr(m, '\n');
    if (*m == 'F') post(do_show, m[1] ? m + 2 : "");
    else if (*m == 'C') {
        uint32_t *to[] = { &scheme_accent, &scheme_match, &scheme_red, &scheme_green, &scheme_yellow, &scheme_select };
        char *at = m + 1;
        for (int i = 0; i < 6 && *at; i++) *to[i] = from_hex(strtoul(at, &at, 16));
        search_repaint();
    } else if (sscanf(m, "Y %d", &gen) == 1) {
        project p = project_parse(lines ? lines : "");
        if (gen == -1) undo_confirmed(p);
        else replace_confirmed(gen, p);
    } else if (sscanf(m, "W %d", &gen) == 1) search_project(gen, project_parse(lines ? lines : ""));
}
