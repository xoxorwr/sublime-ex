#include "drag.h"
#include "groups.h"
#include <math.h>

group *group_first(group *g) {
    while (g->a) g = g->a;
    return g;
}
group *group_next(group *g) {
    while (g->up && g == g->up->b) g = g->up;
    return g->up ? group_first(g->up->b) : NULL;
}

rect group_grid(const group *g) { return (rect){ g->r.l, g->r.t + BAR_H, g->r.r, g->r.b }; }

double group_min(const group *g, int across) {
    double a, b;
    if (g->a) {
        a = group_min(g->a, across);
        b = group_min(g->b, across);
        return g->across == across ? a + b : fmax(a, b);
    }
    view_min(&a, &b);
    return across ? a : b + BAR_H;
}

static double cut(const group *g) {
    double size = g->across ? g->r.r - g->r.l : g->r.b - g->r.t;
    double a = group_min(g->a, g->across), b = group_min(g->b, g->across);
    double at = a + b < size ? fmin(fmax(size * g->share, a), size - b) : size * a / (a + b);
    return floor((g->across ? g->r.l : g->r.t) + at);
}
rect group_line(const group *g) {
    double at = cut(g);
    return g->across ? (rect){ at, g->r.t, at + 1, g->r.b } : (rect){ g->r.l, at, g->r.r, at + 1 };
}

void group_place(group *g, rect r) {
    g->r = r;
    if (!g->a) {
        for (int i = 0; i < g->n; i++) view_fit(g->tabs[i], r.r - r.l, r.b - r.t - BAR_H);
        return;
    }
    rect a = r, b = r;
    if (g->across) { a.r = cut(g); b.l = a.r + 1; }
    else a.b = b.t = cut(g); // a bar has room for the line
    group_place(g->a, a);
    group_place(g->b, b);
}

void group_drag_line(group *g, double x, double y) {
    double size = g->across ? g->r.r - g->r.l : g->r.b - g->r.t;
    if (size <= 0) return;
    g->share = fmin(fmax((g->across ? x - g->r.l : y - g->r.t) / size, 0), 1);
    g->share = (cut(g) - (g->across ? g->r.l : g->r.t)) / size; // no further than it can go
}

static void replace(group **root, group *old, group *new) {
    group *up = old->up;
    new->up = up;
    if (!up) *root = new;
    else if (up->a == old) up->a = new;
    else up->b = new;
}

group *group_split(group **root, group *g, int side) {
    group *up = calloc(1, sizeof *up), *leaf = calloc(1, sizeof *leaf);
    if (!up || !leaf) { free(up); free(leaf); return NULL; }
    int first = side == ZONE_LEFT || side == ZONE_TOP;
    replace(root, g, up);
    up->r = g->r;
    up->share = 0.5;
    up->across = side == ZONE_LEFT || side == ZONE_RIGHT;
    up->a = first ? leaf : g;
    up->b = first ? g : leaf;
    leaf->up = g->up = up;
    return leaf;
}

group *group_remove(group **root, group *g) {
    group *up = g->up;
    if (!up) return g; // the last one stays, empty
    group *other = up->a == g ? up->b : up->a;
    replace(root, up, other);
    free(up);
    free(g);
    return group_first(other);
}
