#pragma once
// `to`, with upper and lower case like the match it replaces (n bytes). malloc'd.
char *keep_case(const char *match, int n, const char *to);
