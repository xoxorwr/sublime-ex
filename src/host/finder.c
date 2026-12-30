// Runs Sublime's file search with a request and a result handler of our own.
#include "build.h"
#include "str.h"

typedef struct { void **vt; search_job *job; } handler;
struct search_job {
    search_spec spec; // Sublime reads this until done
    handler handler;
    search_calls calls;
    void *data;
    int regex, silent, enough, failed; // failed: files where the pattern was too much work
    char problem[300];
    expected compiled; // with the pattern, if replacements are wanted
    cxx_string with;
    void **owned; int nowned;
};

static void *own(search_job *s, void *p) { // free with the search
    s->owned = realloc(s->owned, (s->nowned + 1) * sizeof *s->owned);
    return s->owned[s->nowned++] = p;
}

static cxx_string string8(search_job *s, const char *str) {
    size_t n = strlen(str);
    return (cxx_string){ (n + 1) | 1, n, own(s, copy_part(str, n)) };
}

static cxx_string string32(search_job *s, const char *str) {
    size_t n;
    uint32_t *c = own(s, utf8_decode(str, strlen(str), &n));
    return (cxx_string){ (n + 1) | 1, n, c };
}

static const uint32_t *chars(const cxx_string *s, size_t *n) {
    int is_long = s->cap & 1;
    *n = is_long ? s->len : (s->cap & 0xff) >> 1;
    return is_long ? s->s : (const uint32_t *)((const char *)s + 4);
}

static char *to_utf8(const uint32_t *c, size_t n, size_t *len) {
    char *out = malloc(n * 4 + 1);
    *len = 0;
    for (size_t i = 0; i < n; i++) *len += utf8_put(out + *len, c[i]);
    out[*len] = 0;
    return out;
}

static cxx_vector patterns(search_job *s, char **list, int n) {
    filter_pattern *p = own(s, calloc(n + 1, sizeof *p));
    for (int i = 0; i < n; i++) {
        p[i].pattern = string8(s, list[i]);
        p[i].kind = strchr(list[i], '/') ? FILTER_PATH : *list[i] == '*' && list[i][1] && !strpbrk(list[i] + 1, "*?") ? FILTER_SUFFIX : FILTER_NAME;
    }
    return (cxx_vector){ p, p + n, p + n };
}

static cxx_view view(search_job *s, const char *str) {
    char *c = own(s, strdup(str));
    return (cxx_view){ c, c + strlen(c) };
}

static int by_path(const void *a, const void *b) { return strcmp(((unsaved_file *)a)->path, ((unsaved_file *)b)->path); }

static map_node *tree(map_node *n, int count, map_node *up) { // balanced, from sorted nodes
    if (!count) return NULL;
    map_node *mid = n + count / 2;
    mid->parent = up;
    mid->left = tree(n, count / 2, mid);
    mid->right = tree(mid + 1, count - count / 2 - 1, mid);
    return mid;
}

static void add_unsaved(search_job *s, const unsaved_file *files, int n) {
    unsaved_file *sorted = own(s, malloc((n + 1) * sizeof *sorted));
    map_node *nodes = own(s, calloc(n + 1, sizeof *nodes));
    if (n) memcpy(sorted, files, n * sizeof *sorted);
    qsort(sorted, n, sizeof *sorted, by_path);
    for (int i = 0; i < n; i++) {
        nodes[i].black = 1;
        nodes[i].path = string8(s, sorted[i].path);
        nodes[i].text = string32(s, sorted[i].text);
    }
    map_node *end = (map_node *)&s->spec.root; // its left child is the root
    s->spec.root = tree(nodes, n, end);
    s->spec.first = n ? nodes : end;
    s->spec.nodes = n;
}

// Replacements. Sublime's replace-all runs over the line, with the match and its replacement
// between marks that do not occur in text.
enum { MARK_MATCH = 0xffffd, MARK_WITH, MARK_END = 0x10fffd };

static void prepare_replace(search_job *s, const search_query *q) {
    int flags = 0;
    expected pattern = { 0 };
    FN(void (*)(void *, const void *, const void *, int, int, int, int *), RVA_FIND_PATTERN)
        (&pattern, s->spec.query.s, (uint32_t *)s->spec.query.s + s->spec.query.len, 1, q->match_case, q->word, &flags);
    size_t n;
    const uint32_t *c = chars((cxx_string *)&pattern, &n);
    FN(void (*)(void *, const void *, const void *, int), RVA_REGEX_COMPILE)(&s->compiled, c, c + n, flags);
    FN(void (*)(void *), RVA_U32_FREE)(&pattern);
    cxx_string with = string32(s, q->replace);
    uint32_t *f = own(s, malloc((with.len + 5) * sizeof *f));
    f[0] = MARK_MATCH; f[1] = '$'; f[2] = '&'; f[3] = MARK_WITH;
    memcpy(f + 4, with.s, with.len * sizeof *f);
    f[with.len + 4] = MARK_END;
    s->with = (cxx_string){ (with.len + 6) | 1, with.len + 5, f };
}

static void fill_in(search_job *s, const cxx_string *line, const search_region *regions, found_match *m, int n) {
    expected out = { 0 };
    FN(void (*)(void *, void *, const void *, const void *, int), RVA_REGEX_REPLACE)(&out, s->compiled.value, line, &s->with, 0);
    if (out.ok) {
        size_t len, at = 0, bytes; // at: characters of the line passed
        const uint32_t *c = chars((cxx_string *)&out.value, &len);
        for (size_t i = 0; i < len; i++, at++) {
            if (c[i] != MARK_MATCH) continue;
            size_t match = i + 1, with = match, end;
            while (with < len && c[with] != MARK_WITH) with++;
            for (end = with; end < len && c[end] != MARK_END;) end++;
            if (end == len) break;
            size_t to = at + with - match;
            for (int j = 0; j < n; j++)
                if (regions[j].from == at && regions[j].to == to && !m[j].with) m[j].with = to_utf8(c + with + 1, end - with - 1, &bytes);
            at = to - 1;
            i = end;
        }
    }
    FN(void (*)(void *), RVA_TEXT_FREE)(&out);
}

static int report(search_job *s, const char *path, const search_line *l) {
    const search_region *r = l->regions.from;
    int n = (search_region *)l->regions.to - r, k = 0, more = 1;
    size_t len, bytes = 0;
    const uint32_t *c = chars(&l->text, &len);
    found_match *m = calloc(n + 1, sizeof *m);
    char *text = malloc(len * 4 + 1);
    int *at = malloc((len + 1) * sizeof *at); // character to byte
    for (size_t i = 0; i < len; i++) { at[i] = bytes; bytes += utf8_put(text + bytes, c[i]); }
    text[at[len] = bytes] = 0;
    search_region *used = malloc((n + 1) * sizeof *used);
    for (int i = 0; i < n; i++) {
        if (r[i].from < 0 || r[i].from > (int64_t)len || r[i].to <= r[i].from) continue; // it began on a line above
        int cut = r[i].to > (int64_t)len;
        m[k] = (found_match){ at[r[i].from], at[cut ? len : r[i].to], r[i].from + 1, cut, NULL };
        used[k++] = r[i];
    }
    if (k && s->with.len && s->compiled.ok) fill_in(s, &l->text, used, m, k);
    if (k) more = s->calls.found(s->data, &(found_line){ path, l->number + 1, text, m, k });
    for (int i = 0; i < k; i++) free(m[i].with);
    free(m); free(text); free(at); free(used);
    return more;
}

// The handler. Sublime calls these on the main thread.
static search_job *job_of(void *h) { return ((handler *)h)->job; }
static void on_nothing(void *h) { (void)h; }
static void on_start(void *h, int files, void *spec) { (void)h; (void)files; (void)spec; }

static void stop(search_job *s) { __atomic_store_n(&s->spec.cancel, 1, __ATOMIC_SEQ_CST); }

static void on_result(void *h, const search_result *r) {
    search_job *s = job_of(h);
    if (r->problem >= SEARCH_REGEX_PROBLEM) s->failed++;
    if (s->silent || s->enough || !r->matches) return;
    int is_long = r->path.cap & 1;
    char *path = is_long ? copy_part(r->path.s, r->path.len) : copy_part((const char *)&r->path + 1, (r->path.cap & 0xff) >> 1);
    for (const search_line *l = r->lines.from; l != r->lines.to && !s->enough; l++)
        if (!report(s, path, l)) { s->enough = 1; stop(s); }
    free(path);
}

static void on_error(void *h, const cxx_string *text) { // "Why.  The error occurred ... in regular expression ..."
    search_job *s = job_of(h);
    const char *t = text->cap & 1 ? text->s : (const char *)text + 1, *end = strstr(t, "  The error occurred");
    if (!end) end = strstr(t, " in regular expression");
    int n = end ? (int)(end - t) : (int)strcspn(t, "\n");
    snprintf(s->problem, sizeof s->problem, "Invalid pattern: %.*s", n > 250 ? 250 : n, t);
}

static void on_done(void *h) {
    search_job *s = job_of(h);
    if (!s->silent) {
        if (!*s->problem && s->failed)
            snprintf(s->problem, sizeof s->problem, "The pattern is too complex for %d file%s", s->failed, s->failed == 1 ? "" : "s");
        s->calls.done(s->data, *s->problem ? s->problem : NULL, s->spec.cancel); // Sublime also cancels, at max_result
    }
    if (s->with.len) FN(void (*)(void *), RVA_REGEX_FREE)(&s->compiled);
    FN(void (*)(void *), RVA_FREE_ARENA)(&s->spec);
    for (int i = 0; i < s->nowned; i++) free(s->owned[i]);
    free(s->owned);
    free(s);
}

static void *handler_vt[SEARCH_SLOTS] = {
    on_nothing, on_nothing, [SLOT_SEARCH_START] = on_start, [SLOT_SEARCH_RESULT] = on_result,
    [SLOT_SEARCH_DONE] = on_done, [SLOT_SEARCH_ERROR] = on_error,
};

search_job *host_search(const search_query *q, search_calls calls, void *data) {
    search_job *s = calloc(1, sizeof *s);
    search_spec *p = &s->spec;
    s->calls = calls;
    s->data = data;
    s->handler = (handler){ handler_vt, s };
    p->handler = &s->handler;
    p->arena[3] = p->arena[4] = 0x1000; // block sizes
    p->query = string32(s, q->query);
    p->regex = q->regex; p->match_case = q->match_case; p->word = q->word; p->gitignore = q->gitignore;
    p->follow_links = 1;
    p->max_file = 100 << 20; p->max_result = 16 << 20; // Sublime's defaults
    p->file_filter = (filter){ patterns(s, q->include, q->ninclude), patterns(s, q->exclude, q->nexclude) };
    p->folder_filter.exclude = patterns(s, q->skip_folders, q->nskip_folders);
    cxx_view *folders = own(s, malloc((q->nfolders + 1) * sizeof *folders));
    for (int i = 0; i < q->nfolders; i++) folders[i] = view(s, q->folders[i]);
    p->folders = (cxx_vector){ folders, folders + q->nfolders, folders + q->nfolders };
    if (q->nfiles) {
        cxx_view *files = FN(void *(*)(size_t), RVA_NEW)(q->nfiles * sizeof *files);
        int n = 0;
        for (int i = 0; i < q->nfiles; i++) {
            files[n] = view(s, q->files[i]);
            n += FN(char (*)(const cxx_view *, const filter *), RVA_FILTER_MATCH)(&files[n], &p->file_filter) != 0;
        }
        p->files = (cxx_vector){ files, files + n, files + q->nfiles };
    }
    add_unsaved(s, q->unsaved, q->nunsaved);
    if (q->regex && q->replace) prepare_replace(s, q);
    FN(void (*)(search_spec *), RVA_SEARCH_FILES)(p);
    return s;
}

void host_search_cancel(search_job *s) {
    s->silent = 1;
    stop(s);
}
