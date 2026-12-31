#include "arena.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// With AddressSanitizer, memory that is not handed out is off limits, and so is a gap after each piece.
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
enum { GAP = 16 };
#define allow(p, n) __asan_unpoison_memory_region(p, n)
#define forbid(p, n) __asan_poison_memory_region(p, n)
#else
enum { GAP = 0 };
#define allow(p, n) ((void)0)
#define forbid(p, n) ((void)0)
#endif

enum { ALIGN = 16, LEAST = 8 << 10, MOST = 1 << 20 }; // sizes of blocks; larger only for a larger piece
typedef struct arena_block { _Alignas(ALIGN) struct arena_block *before; size_t size, used; } block;

arena scratch;

static char *data(block *b) { return (char *)(b + 1); }
static size_t taken(size_t size) { return ((size + ALIGN - 1) & ~(size_t)(ALIGN - 1)) + GAP; }

static block *sized(block *b, size_t size) { // new, or resized
    if (!(b = realloc(b, sizeof *b + size))) abort();
    b->size = size;
    return b;
}

void *arena_get(arena *a, size_t size) {
    block *b = a->last;
    size_t n = taken(size);
    if (!b || b->size - b->used < n) {
        size_t next = !b ? LEAST : b->size < MOST / 2 ? b->size * 2 : MOST;
        block *new = sized(NULL, n > next ? n : next);
        new->before = b;
        new->used = 0;
        forbid(data(new), new->size);
        a->last = b = new;
    }
    char *p = data(b) + b->used;
    b->used += n;
    allow(p, size);
    return memset(p, 0, size);
}

void *arena_grow(arena *a, void *old_p, size_t old, size_t size) {
    block *b = a->last;
    char *p = old_p;
    if (!p) return arena_get(a, size);
    if (p + taken(old) == data(b) + b->used) { // the latest piece
        size_t at = p - data(b), need = at + taken(size);
        if (need > b->size && !at) { // alone in its block
            allow(data(b), b->size);
            a->last = b = sized(b, need);
            p = data(b);
        }
        if (need <= b->size) {
            b->used = need;
            forbid(p, b->size - at);
            allow(p, size);
            if (size > old) memset(p + old, 0, size - old);
            return p;
        }
    }
    return memcpy(arena_get(a, size), p, old < size ? old : size);
}

void *arena_more(arena *a, void *list, int n, size_t size) { // room doubles at powers of two
    return n & (n - 1) ? list : arena_grow(a, n ? list : NULL, n * size, (n ? n * 2 : 1) * size);
}

char *arena_copy(arena *a, const char *s, size_t n) { return memcpy(arena_get(a, n + 1), s, n); }

char *arena_text(arena *a, const char *format, ...) {
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    int n = vsnprintf(NULL, 0, format, args);
    if (n < 0) abort();
    char *s = arena_get(a, n + 1);
    vsnprintf(s, n + 1, format, again);
    va_end(again);
    va_end(args);
    return s;
}

static void free_from(block *b) {
    for (block *before; b; b = before) {
        before = b->before;
        allow(data(b), b->size);
        free(b);
    }
}

void arena_empty(arena *a) {
    if (!a->last) return;
    free_from(a->last->before);
    a->last->before = NULL;
    a->last->used = 0;
    forbid(data(a->last), a->last->size);
}

void arena_free(arena *a) {
    block *b = a->last;
    a->last = NULL;
    free_from(b);
}
