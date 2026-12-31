// String helpers that not every C library has.
#pragma once
#include <stddef.h>
#include "arena.h"
#include <stdint.h>

char *find_ignore_case(const char *s, const char *what); // ASCII letters only
uint64_t hash_bytes(uint64_t before, const void *s, size_t len); // before: 0, or the hash of what comes first
uint64_t hash_text(uint64_t before, const char *s);
uint32_t *utf8_decode(arena *a, const char *s, size_t len, size_t *n); // to characters
int utf8_put(char *to, uint32_t c);                     // returns the bytes written, at most 4
