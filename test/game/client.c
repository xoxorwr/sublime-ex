#include <stdio.h>
#include "net.h"

static int frame(int n) {
    int next = n + 1;
    return next;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    int socket = net_open(0);
    printf("connected to %s\n", argc > 1 ? argv[1] : "nobody");
    for (int n = 0; n < 400;) {
        net_send(socket, 4000, &(snapshot){ .tick = n }, sizeof(snapshot));
        snapshot s;
        while (net_read(socket, &s, sizeof s))
            if (s.tick % 10 == 0) printf("tick %d: health %d\n", s.tick, s.health);
        n = frame(n);
        usleep(100000);
    }
    return 0;
}
