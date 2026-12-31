#pragma once
#include "arena.h"
// `to`, with upper and lower case like the match it replaces (n bytes).
char *keep_case(arena *a, const char *match, int n, const char *to);
