// String helpers that not every C library has.
#pragma once
#include <stddef.h>
#include <stdint.h>

char *copy_part(const char *s, size_t n);               // the first n bytes, malloc'd
char *find_ignore_case(const char *s, const char *what); // ASCII letters only
uint64_t hash_bytes(const char *s, size_t len);
uint32_t *utf8_decode(const char *s, size_t len, size_t *n); // to characters, malloc'd
int utf8_put(char *to, uint32_t c);                     // returns the bytes written, at most 4
