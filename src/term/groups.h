// The panel's splits: a tree whose leaves are groups of terminals, each with its own tabs.
#pragma once
#include "term.h"

enum { MAX_TABS = 24, BAR_H = 30 };

typedef struct group {
    struct group *up, *a, *b; // a, b: split in two; else a leaf
    int across;               // a and b are side by side
    double share;             // how much of it a has
    rect r;
    term *tabs[MAX_TABS];
    int n, active;
} group;

group *group_next(group *g);  // the leaf after this one, NULL at the end
group *group_first(group *g); // the first leaf in it
double group_min(const group *g, int across); // the width or height its terminals need
void group_place(group *g, rect r);
rect group_grid(const group *g);
rect group_line(const group *g); // between a and b
void group_drag_line(group *g, double x, double y);
group *group_split(group **root, group *g, int side); // an empty leaf at that side (ZONE_*) of g
group *group_remove(group **root, group *g);          // frees an empty leaf; the one to use instead
