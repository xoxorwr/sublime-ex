#include "hashes.h"

static int find(const hashes *s, uint64_t h) {
    int i = s->n - 1;
    while (i >= 0 && s->list[i] != h) i--;
    return i;
}

int hashes_have(const hashes *s, uint64_t h) { return find(s, h) >= 0; }

void hashes_put(hashes *s, uint64_t h, int in) {
    int i = find(s, h);
    if (in == (i >= 0)) return;
    if (!in) { s->list[i] = s->list[--s->n]; return; }
    if (s->n == s->room) {
        int room = s->room ? s->room * 2 : 64;
        s->list = arena_grow(&s->mem, s->list, s->room * sizeof *s->list, room * sizeof *s->list);
        s->room = room;
    }
    s->list[s->n++] = h;
}
