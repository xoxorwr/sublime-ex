// File filters as in VS Code, turned into patterns for Sublime.
#pragma once
typedef struct { char **list; int n; } filters;
void filters_add(filters *f, const char *text, char **folders, int nfolders, int contents); // contents: of matching folders too
void filters_copy(filters *f, const char *pattern);
void filters_free(filters *f);
