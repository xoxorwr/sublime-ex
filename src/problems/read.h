// Finds what compilers complain about in their output.
#pragma once
#include <stddef.h>

enum { P_ERROR, P_WARNING, P_NOTE, P_COLUMN }; // P_COLUMN: only the column of the last one, from the ^ below its line
typedef struct { const char *path, *text; int line, col, kind; } found; // col: 0 if unknown. Valid during the call only
typedef void found_fn(void *arg, const found *f);

typedef struct {
    char line[4096]; int n, escape, back; // the line so far, without colors; back: after a \r
    char dirs[6][1024]; int ndirs;        // folders that make went into
    int kind; char text[1024];            // Rust: the place comes on the next line. kind: -1 if there is none
    int go;                               // Go does not say "error"
    int since;                            // lines since the last one
} reading;

void reading_reset(reading *r);
void reading_feed(reading *r, const char *s, size_t n, found_fn *add, void *arg); // in pieces of any size
