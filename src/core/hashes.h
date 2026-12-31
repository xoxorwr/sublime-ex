// A set of texts, kept as hashes.
#pragma once
#include "arena.h"
#include <stdint.h>

typedef struct { arena mem; uint64_t *list; int n, room; } hashes;

int hashes_have(const hashes *s, uint64_t h);
void hashes_put(hashes *s, uint64_t h, int in); // in: add it, else take it out
