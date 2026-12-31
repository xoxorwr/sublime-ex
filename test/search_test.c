// Search helpers without Sublime: make check
#include "filters.h"
#include "git.h"
#include "hashes.h"
#include "json.h"
#include "keep_case.h"
#include "read.h"
#include "search.h"
#include "str.h"
#include <assert.h>
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#endif

static arena mem;

static void shown(const char *raw, const char *word) {
    int at, start = strstr(raw, word) - raw;
    char *s = snippet(&mem, raw, strlen(raw), start, &at);
    assert(!strncmp(s + at, word, strlen(word)));
}

static char *apply(const char *data, results *r, char **with) {
    size_t n;
    char *s = replace_apply(&mem, data, strlen(data), r, &r->files[0], with, &n);
    if (s) { s[n] = 0; assert(strlen(s) == n); }
    return s;
}

static void cased(const char *match, const char *to, const char *want) {
    char *s = keep_case(&mem, match, strlen(match), to);
    assert(!strcmp(s, want));
}

static void filtered(const char *text, const char *want) {
    char all[500] = "", *folders[] = { "/p/" };
    filters f = { .mem = &mem };
    filters_add(&f, text, folders, 1, 1);
    for (int i = 0; i < f.n; i++) strcat(strcat(all, i ? " " : ""), f.list[i]);
    if (strcmp(all, want)) { fprintf(stderr, "%s: %s\n", text, all); abort(); }
}

static void arenas(void) {
    arena a = { 0 };
    int *list = NULL, n = 0;
    char *words[3000];
    for (int i = 0; i < 3000; i++) { // a list and texts, mixed
        arena_add(&a, list, n) = i;
        words[i] = arena_text(&a, "word %d", i);
        assert((uintptr_t)words[i] % 16 == 0);
    }
    for (int i = 0; i < 3000; i++) { assert(list[i] == i && atoi(words[i] + 5) == i); }
    char *big = arena_get(&a, 5 << 20), *s = arena_copy(&a, "abc", 2);
    assert(!big[(5 << 20) - 1] && !strcmp(s, "ab"));
    arena_empty(&a);
    char *g = arena_grow(&a, NULL, 0, 10), *more;
    strcpy(g, "grows");
    more = arena_grow(&a, g, 10, 8 << 20); // alone in its block, and larger than it
    assert(!strcmp(more, "grows") && !more[10] && !more[(8 << 20) - 1]);
    assert(arena_grow(&a, more, 8 << 20, (8 << 20) + 1) && arena_get(&a, 1));
    arena_free(&a);
    arena_free(&a);
#ifdef __SANITIZE_ADDRESS__
    char *old = arena_get(&a, 10);
    assert(!__asan_address_is_poisoned(old + 9) && __asan_address_is_poisoned(old + 10));
    arena_empty(&a);
    assert(__asan_address_is_poisoned(old));
    arena_free(&a);
#endif
    hashes h = { 0 };
    for (int i = 1; i < 500; i++) hashes_put(&h, i, 1);
    for (int i = 1; i < 500; i += 2) { hashes_put(&h, i, 0); hashes_put(&h, i, 0); }
    for (int i = 1; i < 500; i++) assert(hashes_have(&h, i) == !(i % 2));
    arena_free(&h.mem);
}

static void jsons(void) {
    json *j = json_read(&mem, " {\"a\": [1, -2.5e1, true, null, {}], \"t\":\"q\\\"\\n\\u00e9\\ud83d\\ude00\\u0000\", \"o\" : {\"k\":\"v\", \"n\": 7} } ");
    json *l = json_get(j, "a")->first;
    assert(l->number == 1 && l->next->number == -25 && l->next->next->type == J_BOOL && l->next->next->next->next->type == J_OBJECT);
    assert(!strcmp(json_text(j, "t"), "q\"\né😀\xef\xbf\xbd") && !strcmp(json_text(json_get(j, "o"), "k"), "v"));
    assert(json_get(j, "o")->raw_len == 17 && json_number(json_get(j, "o"), "n", 0) == 7 && json_number(json_get(j, "none"), "n", 3) == 3 && !*json_text(j, "a"));
    static const char *const bad[] = { "", "{", "[1", "[1 2]", "{\"a\"}", "{\"a\":}", "\"x", "\"\\", "\"\\u12\"", "tru", "1 2", "[,]", "{\"a\":1,}", "-" };
    for (int i = 0; i < 13; i++) if (json_read(&mem, bad[i])) { fprintf(stderr, "read: %s\n", bad[i]); abort(); }
    char deep[200];
    memset(deep, '[', 199); deep[199] = 0;
    assert(!json_read(&mem, deep));
    const char *odd = "a\"\\\n\x01é";
    json *back = json_read(&mem, json_quote(&mem, odd));
    assert(back && !strcmp(back->text, odd));
}

static void type(const char *s) { find.f[F_REPLACE] = (field){ 0 }; find_type(F_REPLACE, s); }

// What compilers print, colors included. Each problem is given as "kind path line:col text".
static char heard[4000];
static void hear(void *arg, const found *f) {
    (void)arg;
    if (f->kind == P_COLUMN) sprintf(heard + strlen(heard), "^%d|", f->col);
    else if (f->kind == P_DETAIL) sprintf(heard + strlen(heard), "- %s|", f->text);
    else sprintf(heard + strlen(heard), "%c %s %d:%d %s|", "EWN"[f->kind], f->path, f->line, f->col, f->text);
}
static void read_as(const char *out, const char *want) {
    static reading r;
    for (int size = 1; size < 2000; size = size * 7 + 3) { // it arrives in pieces
        reading_reset(&r);
        *heard = 0;
        for (size_t i = 0, n = strlen(out); i < n; i += size) reading_feed(&r, out + i, n - i < size ? n - i : size, hear, NULL);
        if (strcmp(heard, want)) { fprintf(stderr, "wanted %s\n   got %s\n", want, heard); abort(); }
    }
}
static void compilers(void) {
    read_as("\033[01m\033[Ka.c:\033[m\033[K In function 'main':\r\n\033[01m\033[Ka.c:6:7:\033[m\033[K \033[01;31m\033[Kerror: \033[m\033[Kno member\r\n"
            "    6 |     x.y = 1;\r\n      |       ^\r\na.c:3:6: note: declared here\r\na.c:5:21: warning: unused [\033]8;;https://x.y/z\a-Wunused\033]8;;\a]\r\n",
            "E a.c 6:7 no member|N a.c 3:6 declared here|W a.c 5:21 unused [-Wunused]|");
    read_as("/usr/bin/ld: /tmp/x.o: in function `main':\n/x/l.c:2:(.text+0x5): undefined reference to `nope'\ncollect2: error: ld returned 1 exit status\n",
            "E /x/l.c 2:0 undefined reference to `nope'|");
    read_as("\033[1mapp.d(8): \033[1;31mError: \033[mno property\r\n    p.heath = 1;\r\n     ^\r\n\033[1mapp.d(2): \033[1;31m       \033[mdid you mean\r\n"
            "app.d(11,8): Deprecation: old\nMakefile:12: *** missing separator.  Stop.\n",
            "E app.d 8:0 no property|^6|N app.d 2:0 did you mean|W app.d 11:8 old|E Makefile 12:0 missing separator.  Stop.|");
    read_as("error[E0308]: mismatched types\n --> src/m.rs:3:18\n  |\nwarning: unused\n  --> m.rs:1:1\nerror: aborting due to 1 previous error\n",
            "E src/m.rs 3:18 mismatched types|W m.rs 1:1 unused|");
    read_as("error[E0061]: this function takes 2 arguments\n --> a.rs:9:5\n  |\n9 |     hit(1);\n  |     ^^^--- argument #2 is missing\n  |\n"
            "note: function defined here\n --> a.rs:3:4\n  |\n3 | fn hit(n: i32, m: i32) {}\n  |    ^^^         ------\nhelp: provide the argument\n  |\n"
            "9 |     hit(1, /* i32 */);\n  |          +++++++++++\n\nwarning: unused variable: `p`\n  --> a.rs:12:8\n   |\n12 | fn eat(p: P) {}\n"
            "   |        ^ help: prefix it: `_p`\n   |\n   = note: `#[warn(unused)]` on by default\n   = note: other\n\n   | nothing\n",
            "E a.rs 9:5 this function takes 2 arguments|- argument #2 is missing|N a.rs 3:4 function defined here|- help: provide the argument|"
            "- hit(1, /* i32 */);|W a.rs 12:8 unused variable: `p`|- help: prefix it: `_p`|- other|");
    read_as("# m\n./m.go:8:6: f redeclared in this block\n\t./m.go:7:6: other declaration of f\n./m.go:12:4: not enough arguments in call to f\n"
            "\thave (number)\n\twant (int, string)\nok\n\tnot this\n",
            "E ./m.go 8:6 f redeclared in this block|N ./m.go 7:6 other declaration of f|E ./m.go 12:4 not enough arguments in call to f|"
            "- have (number)|- want (int, string)|");
    read_as("a.zig:7:7: error: no field named 'heath' in struct 'a.P'\n    p.heath = 2;\n      ^~~~~\na.zig:1:11: note: struct declared here\n"
            "referenced by:\n    main: /usr/lib/zig/std/start.zig:788:64\n",
            "E a.zig 7:7 no field named 'heath' in struct 'a.P'|^7|N a.zig 1:11 struct declared here|");
    read_as("./m.go:3:2: not Go yet\n# m\n./m.go:4:2: undefined: foo\n", "E ./m.go 4:2 undefined: foo|");
    read_as("/x/m.odin(4:11) Error: Cannot convert \nm.zig:5:5: error: use of x\nsrc/a.ts(3,5): error TS2304: Cannot find\n",
            "E /x/m.odin 4:11 Cannot convert|E m.zig 5:5 use of x|E src/a.ts 3:5 Cannot find|");
    read_as("[INFO] [ app.d:94 ] pack: 366 errors\n12:30:45: started\n[1/9] error\r[2/9] a.c\r\nsee localhost:4000: ok\n(3) error: x\n:4: error: y\n", "");
}

int main(void) {
    compilers();
    cased("NEEDLE", "pin", "PIN"); cased("needle", "Pin", "pin"); cased("Needle", "pin", "Pin");
    cased("needleBox", "PinBox", "pinBox"); cased("12", "pin", "pin"); cased("Foo-BAR", "one-two", "One-TWO");
    cased("FOO_bar", "one_two", "ONE_two"); cased("FOO_BAR", "onetwo", "ONETWO"); cased("", "Pin", "Pin");

    assert(git_letter("??") == 'U' && git_letter(" M") == 'M' && git_letter("M ") == 'M' && git_letter("AM") == 'A');
    assert(git_letter("UU") == '!' && git_letter("AA") == '!' && git_letter("R ") == 'R');

    const char *now = find.f[F_REPLACE].s; // this field does not start searches
    type("one"); find_keep(); type("two"); find_keep(); find_keep(); type("dra");
    assert(!find_browse(F_REPLACE, 1));
    assert(find_browse(F_REPLACE, -1) && !strcmp(now, "two"));
    assert(find_browse(F_REPLACE, -1) && !strcmp(now, "one") && !find_browse(F_REPLACE, -1));
    assert(find_browse(F_REPLACE, 1) && find_browse(F_REPLACE, 1) && !strcmp(now, "dra") && !find_browse(F_REPLACE, 1));
    char many[20];
    for (int i = 0; i < 60; i++) { sprintf(many, "t%d", i); type(many); find_keep(); }
    int back = 0;
    while (find_browse(F_REPLACE, -1)) back++;
    assert(back == 49 && !strcmp(now, "t10"));

    shown("\t  int needle;", "needle");
    shown("a\tneedle", "needle");
    char far[200] = "";
    for (int i = 0; i < 60; i++) strcat(far, "é");
    shown(strcat(far, "needle"), "needle");

    project one = project_parse("D/a\nM/a/z\nO/a/b"), two = project_parse("D/a/\nD/x/y");
    assert(one.nfolders == 1 && one.nopen == 2 && !strcmp(one.open[0], "/a/b"));
    assert(project_modified(&one, "/a/z") && !project_modified(&one, "/a/b"));
    assert(!strcmp(project_relative(&mem, &one, "/a/b/c"), "b/c") && !strcmp(project_relative(&mem, &one, "/ab/c"), "/ab/c"));
    assert(!strcmp(project_relative(&mem, &two, "/a/b/c"), "a/b/c") && !strcmp(project_relative(&mem, &two, "/x/y/z"), "y/z"));

    project both = project_parse("Ma\nTt\nMb\nX*.o\nN.git\nN.svn");
    assert(both.nmodified == 2 && !strcmp(both.unsaved[0], "t") && !both.unsaved[1] && both.nskip_files == 1 && both.nskip_folders == 2);

    filtered(" *.{c, h} ,, src/", "*.c *.c/* *.h *.h/* src src/*");
    filtered("./lib, **/x/**, a/**/b", "/p/lib /p/lib/* x x/* a/b a/b/* a/*/b a/*/b/*");
    filtered("a}b,**,/d/", "a}b a}b/* d d/*");
    filtered("x.{a,b}.{c,d}", "x.a.c x.a.c/* x.a.d x.a.d/* x.b.c x.b.c/* x.b.d x.b.d/*");

    size_t nc;
    uint32_t *c = utf8_decode(&mem, "aé€😀\xff\xc3", 12, &nc);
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
    jsons();
    arena_free(&mem);
    arena_free(&one.mem); arena_free(&two.mem); arena_free(&both.mem);
    results_free(&r);
    arenas();
    puts("search helpers ok");
}
