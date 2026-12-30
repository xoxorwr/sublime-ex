// Search helpers without Sublime: make check
#include "filters.h"
#include "git.h"
#include "history.h"
#include "keep_case.h"
#include "search.h"
#include "str.h"
#include <assert.h>

static void shown(const char *raw, const char *word) {
    int at, start = strstr(raw, word) - raw;
    char *s = snippet(raw, strlen(raw), start, &at);
    assert(!strncmp(s + at, word, strlen(word)));
    free(s);
}

static char *apply(const char *data, results *r, char **with) {
    size_t n;
    char *s = replace_apply(data, strlen(data), r, &r->files[0], with, &n);
    if (s) { s[n] = 0; assert(strlen(s) == n); }
    return s;
}

static void cased(const char *match, const char *to, const char *want) {
    char *s = keep_case(match, strlen(match), to);
    assert(!strcmp(s, want));
    free(s);
}

static void filtered(const char *text, const char *want) {
    char all[500] = "", *folders[] = { "/p/" };
    filters f = { 0 };
    filters_add(&f, text, folders, 1, 1);
    for (int i = 0; i < f.n; i++) strcat(strcat(all, i ? " " : ""), f.list[i]);
    if (strcmp(all, want)) { fprintf(stderr, "%s: %s\n", text, all); abort(); }
    filters_free(&f);
}

static void type(const char *s) { find.f[F_REPLACE] = (field){ 0 }; field_insert(&find.f[F_REPLACE], s, strlen(s)); }

int main(void) {
    cased("NEEDLE", "pin", "PIN"); cased("needle", "Pin", "pin"); cased("Needle", "pin", "Pin");
    cased("needleBox", "PinBox", "pinBox"); cased("12", "pin", "pin"); cased("Foo-BAR", "one-two", "One-TWO");
    cased("FOO_bar", "one_two", "ONE_two"); cased("FOO_BAR", "onetwo", "ONETWO"); cased("", "Pin", "Pin");

    assert(git_letter("??") == 'U' && git_letter(" M") == 'M' && git_letter("M ") == 'M' && git_letter("AM") == 'A');
    assert(git_letter("UU") == '!' && git_letter("AA") == '!' && git_letter("R ") == 'R');

    const char *now = find.f[F_REPLACE].s; // this field does not start searches
    type("one"); history_keep(); type("two"); history_keep(); history_keep(); type("dra");
    assert(!history_move(F_REPLACE, 1));
    assert(history_move(F_REPLACE, -1) && !strcmp(now, "two"));
    assert(history_move(F_REPLACE, -1) && !strcmp(now, "one") && !history_move(F_REPLACE, -1));
    assert(history_move(F_REPLACE, 1) && history_move(F_REPLACE, 1) && !strcmp(now, "dra") && !history_move(F_REPLACE, 1));
    char many[20];
    for (int i = 0; i < 60; i++) { sprintf(many, "t%d", i); type(many); history_keep(); }
    int back = 0;
    while (history_move(F_REPLACE, -1)) back++;
    assert(back == 49 && !strcmp(now, "t10"));

    shown("\t  int needle;", "needle");
    shown("a\tneedle", "needle");
    char far[200] = "";
    for (int i = 0; i < 60; i++) strcat(far, "é");
    shown(strcat(far, "needle"), "needle");

    project one = project_parse("D/a\nM/a/z\nO/a/b"), two = project_parse("D/a/\nD/x/y");
    assert(one.nfolders == 1 && one.nopen == 2 && !strcmp(one.open[0], "/a/b"));
    assert(project_modified(&one, "/a/z") && !project_modified(&one, "/a/b"));
    assert(!strcmp(project_relative(&one, "/a/b/c"), "b/c") && !strcmp(project_relative(&one, "/ab/c"), "/ab/c"));
    assert(!strcmp(project_relative(&two, "/a/b/c"), "a/b/c") && !strcmp(project_relative(&two, "/x/y/z"), "y/z"));

    project both = project_parse("Ma\nTt\nMb\nX*.o\nN.git\nN.svn");
    assert(both.nmodified == 2 && !strcmp(both.unsaved[0], "t") && !both.unsaved[1] && both.nskip_files == 1 && both.nskip_folders == 2);

    filtered(" *.{c, h} ,, src/", "*.c *.c/* *.h *.h/* src src/*");
    filtered("./lib, **/x/**, a/**/b", "/p/lib /p/lib/* x x/* a/b a/b/* a/*/b a/*/b/*");
    filtered("a}b,**,/d/", "a}b a}b/* d d/*");
    filtered("x.{a,b}.{c,d}", "x.a.c x.a.c/* x.a.d x.a.d/* x.b.c x.b.c/* x.b.d x.b.d/*");

    size_t nc;
    uint32_t *c = utf8_decode("aé€😀\xff\xc3", 12, &nc);
    char back8[40];
    int nb = 0;
    for (size_t i = 0; i < nc; i++) nb += utf8_put(back8 + nb, c[i]);
    assert(nc == 6 && c[1] == 0xe9 && c[2] == 0x20ac && c[3] == 0x1f600 && nb == 16 && !memcmp(back8, "aé€😀\xef\xbf\xbd\xef\xbf\xbd", 16));

    results r = { 0 };
    results_line(&r, "/a/f", 1, "\"é x\tx"); results_hit(&r, 4, 5, 4, 0, "[x]\n\\"); results_hit(&r, 6, 7, 6, 0, NULL);
    results_line(&r, "/a/f", 3, "x"); results_hit(&r, 0, 1, 1, 0, NULL);
    results_line(&r, "/a/g", 7, "q"); results_hit(&r, 0, 1, 1, 1, NULL);
    assert(r.nfiles == 2 && r.files[0].count == 3 && r.nhits == 4 && r.nlines == 3 && r.hits[3].cut && !r.hits[1].with);
    assert(!strcmp(r.hits[0].with, "[x]\n\\") && r.hits[2].line == 3 && r.files[1].first == 3 && r.hits[2].src == 1);
    char *with[] = { "yy", "", "z" };
    assert(!strcmp(apply("\"é x\tx\r\nb\nx", &r, with), "\"é yy\t\r\nb\nz"));
    assert(!strcmp(apply("\xef\xbb\xbf\"é x\tx\nb\nx\r\nend\n", &r, with), "\xef\xbb\xbf\"é yy\t\nb\nz\r\nend\n"));
    assert(!apply("\"é x\tx\r\nb\nxx", &r, with) && !apply("\"é x\tx\rb\nb\nx", &r, with) && !apply("\"é x\tx\r\n", &r, with));
    char *some[] = { NULL, "B", NULL }; // leave the first and last match alone
    assert(!strcmp(apply("\"é x\tx\r\nb\nx", &r, some), "\"é x\tB\r\nb\nx"));
    puts("search helpers ok");
}
