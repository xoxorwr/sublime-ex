#include <stdio.h>
#include "b.h"

int main(void) {
    struct player p = { 0 };
    int late;
    p.heath = 100;
    respawn(p);
    printf("player %s\n", p.id);
    return 0;
}
