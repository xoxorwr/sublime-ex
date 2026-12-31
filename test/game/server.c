#include <stdio.h>
#include "net.h"

typedef struct { float x, y; } vec2;
typedef struct { int id, health, deaths; vec2 pos; const char *name; } player;
typedef struct { player list[2]; int tick; } server;

static void apply_damage(server *s, player *p, int amount) {
    p->health -= amount;
    if (p->health > 0) return;
    p->deaths++;
    p->health = 100;
    printf("tick %d: %s respawns\n", s->tick, p->name);
}

static void server_tick(server *s) {
    s->tick++;
    for (int i = 0; i < 2; i++) {
        player *p = &s->list[i];
        p->pos.x += 0.5f;
        apply_damage(s, p, 25 + i);
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    server s = { { { 1, 100, 0, { 1, 2 }, "ann" }, { 2, 60, 0, { 12.5f, 3 }, "bob" } }, 0 };
    int socket = net_open(4000), client = 0;
    printf("listening on port 4000\n");
    while (s.tick < 400) {
        snapshot hello;
        int from = net_read(socket, &hello, sizeof hello);
        if (from && from != client) { client = from; printf("a client joined\n"); }
        server_tick(&s);
        if (client) net_send(socket, client, &(snapshot){ s.tick, s.list[0].health }, sizeof(snapshot));
        usleep(100000);
    }
    return 3;
}
