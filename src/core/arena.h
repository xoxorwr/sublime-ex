// Memory for things that go away together: take pieces from an arena, then free it as a whole.
// An arena that is all zeros is empty. It has one owner; it is not for several threads at once.
#pragma once
#include <stddef.h>

typedef struct { struct arena_block *last; } arena;

void *arena_get(arena *a, size_t size); // zeroed
void *arena_grow(arena *a, void *p, size_t old, size_t size); // may move it; p: NULL, or a piece of `old` bytes
char *arena_copy(arena *a, const char *s, size_t n); // with a zero byte added
char *arena_text(arena *a, const char *format, ...) __attribute__((format(printf, 2, 3)));
void arena_empty(arena *a); // to use again: keeps a block
void arena_free(arena *a);  // may itself be in that memory

// One more place in a list of n, to assign to: arena_add(a, list, n) = x. Only for lists that are never cut.
#define arena_add(a, list, n) (*((list) = arena_more(a, list, n, sizeof *(list)), (n)++, &(list)[(n) - 1]))
void *arena_more(arena *a, void *list, int n, size_t size);

// For one drawing: emptied after each window is drawn. Main thread only.
extern arena scratch;
