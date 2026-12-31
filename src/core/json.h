// Reads JSON into an arena. All readers accept NULL, so a path through missing parts is fine.
#pragma once
#include "arena.h"

enum { J_NULL, J_BOOL, J_NUMBER, J_TEXT, J_LIST, J_OBJECT };
typedef struct json {
    int type;
    const char *key;          // in an object
    const char *text;         // J_TEXT
    double number;            // J_NUMBER, J_BOOL
    struct json *first, *next; // what a list or an object holds; the next one in the same
    const char *raw; int raw_len; // as it was written, in the text that was read
} json;

json *json_read(arena *a, const char *s); // NULL if malformed
json *json_get(const json *j, const char *key);
const char *json_text(const json *j, const char *key); // "" if there is none
double json_number(const json *j, const char *key, double other);
char *json_quote(arena *a, const char *s); // as a JSON string, with the quotes
