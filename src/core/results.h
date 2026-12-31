// What to search for, and what was found.
#pragma once
#include "arena.h"
#include <stdint.h>

enum { F_QUERY, F_REPLACE, F_INCLUDE, F_EXCLUDE, NFIELDS };
enum { O_CASE, O_WORD, O_REGEX, O_IGNORE, O_OPEN_ONLY, O_KEEP_CASE, NOPTS };
typedef struct { int gen, opts[NOPTS]; char f[NFIELDS][256]; } request;

typedef struct { char *path, *rel; int first, count, left; char git; } file; // left: not dismissed; git: status letter
typedef struct { char *text; int number; } source_line; // as in the file, without \n
typedef struct {
    char *text; int file, line, col, start, len; // shown text, with the match at start
    int src, from, to;                           // the match in lines[src]
    int gone;                                    // dismissed, so not replaced either
    int cut;                                     // goes on past this line: shown, but not replaced
    char *with;                                  // with a regex: the replacement, $1 filled in
} hit;
typedef struct {
    arena mem; // holds all of it
    file *files; int nfiles;
    hit *hits; int nhits;
    source_line *lines; int nlines;
} results;

void results_free(results *r);
// Adding what a search finds: a line, in a new file if the path changed, then its matches.
void results_line(results *r, const char *path, int number, const char *text);
hit *results_hit(results *r, int from, int to, int col, int cut, const char *with); // from, to: bytes; with: or NULL
char *snippet(arena *a, const char *raw, int len, int start, int *at); // trimmed line with the match in view, now at *at
