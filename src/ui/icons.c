#include "icons.h"
#include "sublime.h"
#include <math.h>

// On a 16x16 grid. "M x y": start a line, "L x y": continue it,
// "A x y r from to": arc in degrees, clockwise from the right, "D x y r": dot, "W r": half the width of lines from here on.
static const char *const shapes[NICONS] = {
    [ICON_REFRESH] = "A 8 8 5 -20 270 M 8 0.8 L 10.2 3 L 8 5.2",
    [ICON_CLEAR] = "M 2 3.5 L 14 3.5 M 2 7.5 L 8 7.5 M 2 11.5 L 6.5 11.5 M 9.5 8.5 L 14 13 M 14 8.5 L 9.5 13",
    [ICON_TREE] = "M 2 3.5 L 8 3.5 M 4 3.5 L 4 12.5 L 7 12.5 M 4 8 L 7 8 M 8.5 8 L 14 8 M 8.5 12.5 L 14 12.5",
    [ICON_LIST] = "M 2 3.5 L 14 3.5 M 2 8 L 14 8 M 2 12.5 L 14 12.5",
    [ICON_COLLAPSE] = "M 5 4.5 L 5 2.5 L 13.5 2.5 L 13.5 11 L 11.5 11 M 2.5 5 L 11 5 L 11 13.5 L 2.5 13.5 L 2.5 5 M 4.7 9.25 L 8.8 9.25",
    [ICON_EXPAND] = "M 5 4.5 L 5 2.5 L 13.5 2.5 L 13.5 11 L 11.5 11 M 2.5 5 L 11 5 L 11 13.5 L 2.5 13.5 L 2.5 5 M 4.7 9.25 L 8.8 9.25 M 6.75 7.2 L 6.75 11.3",
    [ICON_MORE] = "D 3.5 8 1.1 D 8 8 1.1 D 12.5 8 1.1",
    [ICON_REPLACE] = "M 2.5 3 L 9 3 L 9 7 M 7 5 L 9 7 L 11 5 M 5 9.5 L 13 9.5 L 13 13.5 L 5 13.5 L 5 9.5",
    [ICON_REPLACE_ALL] = "M 2.5 1.5 L 9 1.5 L 9 5.5 M 7 3.5 L 9 5.5 L 11 3.5 M 5 8 L 13 8 L 13 12 L 5 12 L 5 8 M 2.5 10.5 L 2.5 14.5 L 10.5 14.5",
    [ICON_CLOSE] = "M 4 4 L 12 12 M 12 4 L 4 12",
    [ICON_BOOK] = "M 8 4 L 6.5 3 L 1.8 3 L 1.8 12.2 L 6.5 12.2 L 8 13.2 L 9.5 12.2 L 14.2 12.2 L 14.2 3 L 9.5 3 L 8 4 L 8 13",
    [ICON_GEAR] = ("A 8 8 1.8 0 360 A 8 8 4.3 0 360 M 8 1.7 L 8 3.7 M 8 12.3 L 8 14.3 M 1.7 8 L 3.7 8 M 12.3 8 L 14.3 8 "
                  "M 3.55 3.55 L 4.95 4.95 M 11.05 11.05 L 12.45 12.45 M 12.45 3.55 L 11.05 4.95 M 4.95 11.05 L 3.55 12.45"),
    [ICON_FILE] = "M 9.5 2.5 L 3 2.5 L 3 13.5 L 13 13.5 L 13 6 L 9.5 2.5 L 9.5 6 L 13 6",
    [ICON_SOURCE] = "M 6.5 2.8 L 2 12 M 11 5 L 11 11 M 8.4 6.5 L 13.6 9.5 M 13.6 6.5 L 8.4 9.5",
    [ICON_MARKUP] = "M 6 4.5 L 2.5 8 L 6 11.5 M 10 4.5 L 13.5 8 L 10 11.5",
    [ICON_CSS] = "M 6 3 L 4.2 3 L 4.2 7 L 3 8 L 4.2 9 L 4.2 13 L 6 13 M 10 3 L 11.8 3 L 11.8 7 L 13 8 L 11.8 9 L 11.8 13 L 10 13",
    [ICON_TEXT] = "M 2.5 3.5 L 6 3.5 M 4.25 3.5 L 4.25 6.5 M 8 3.5 L 13.5 3.5 M 8 6.5 L 13.5 6.5 M 2.5 9.5 L 13.5 9.5 M 2.5 12.5 L 10 12.5",
    [ICON_RIGHT] = "M 6 3.8 L 10.2 8 L 6 12.2",
    [ICON_ARROW_UP] = "M 8 13 L 8 3 M 4 7 L 8 3 L 12 7",
    [ICON_ARROW_DOWN] = "M 8 3 L 8 13 M 4 9 L 8 13 L 12 9",
    [ICON_SELECTION] = "M 4 2.5 L 2 2.5 L 2 13.5 L 4 13.5 M 12 2.5 L 14 2.5 L 14 13.5 L 12 13.5 M 5 5.5 L 11 5.5 M 5 8 L 11 8 M 5 10.5 L 8.5 10.5",
    [ICON_PLUS] = "M 8 3 L 8 13 M 3 8 L 13 8",
    [ICON_PLAY] = "M 4.5 3 L 12.5 8 L 4.5 13 L 4.5 3",
    [ICON_BUG] = ("A 8 9 3.6 0 360 M 8 5.4 L 8 12.6 M 5.2 2.6 L 6.6 5.2 M 10.8 2.6 L 9.4 5.2 M 1.8 6 L 4.8 7.4 M 1.5 9.4 L 4.4 9.4 "
                 "M 2.2 13 L 5.2 11.4 M 14.2 6 L 11.2 7.4 M 14.5 9.4 L 11.6 9.4 M 13.8 13 L 10.8 11.4"),
    [ICON_CONTINUE] = "M 3 3 L 3 13 M 6 3 L 13.5 8 L 6 13 L 6 3",
    [ICON_PAUSE] = "M 5.5 3 L 5.5 13 M 10.5 3 L 10.5 13",
    [ICON_OVER] = "A 7.5 8.5 5.5 190 345 M 13.4 3 L 13.4 7.2 L 9.2 7.2 D 7.5 12.5 1.2",
    [ICON_INTO] = "M 8 1.5 L 8 9.5 M 4.8 6.3 L 8 9.5 L 11.2 6.3 D 8 13.2 1.2",
    [ICON_OUT] = "M 8 10 L 8 2 M 4.8 5.2 L 8 2 L 11.2 5.2 D 8 13.2 1.2",
    [ICON_RESTART] = "A 8 8.4 5 -10 280 M 6.6 1.2 L 9 3.4 L 6.6 5.6",
    [ICON_STOP] = "M 4 4 L 12 4 L 12 12 L 4 12 L 4 4",
    [ICON_DOT] = "D 8 8 3.6",
    [ICON_RUNNING] = "W 1 M 5.5 4.8 L 11.3 8 L 5.5 11.2 L 5.5 4.8 M 6.5 6.4 L 6.5 9.6 L 9.5 8 L 6.5 6.4", // solid: a state, not a button
    [ICON_PAUSED] = "W 1.1 M 5.6 5 L 5.6 11 M 10.4 5 L 10.4 11",
    [ICON_RING] = "A 8 8 3.4 0 360",
    [ICON_EDIT] = "M 10.8 2.8 L 13.2 5.2 L 5.6 12.8 L 2.6 13.4 L 3.2 10.4 L 10.8 2.8 M 9.2 4.4 L 11.6 6.8",
    [ICON_FOLDER] = "M 1.5 12.5 L 1.5 3.5 L 6 3.5 L 7.5 5.5 L 14.5 5.5 L 14.5 12.5 L 1.5 12.5",
    [ICON_SEARCH] = "A 7 7 4.5 0 360 M 10.2 10.2 L 14 14",
    [ICON_RUN_DEBUG] = ("M 7.5 5.5 L 7.5 1.5 L 15 6.5 L 10.8 9.3 A 5.5 10.7 2.7 0 360 M 1.2 8 L 3.2 9.3 M 1.2 13.8 L 3.2 12.3 "
                        "M 9.8 13.8 L 7.8 12.3"),
    [ICON_WARNING] = "M 8 2 L 14.5 13.5 L 1.5 13.5 L 8 2 M 8 6.5 L 8 9.8 D 8 11.8 0.7",
    [ICON_ERROR] = "M 8 3 L 13 8 L 8 13 L 3 8 L 8 3 M 8 4.2 L 11.8 8 L 8 11.8 L 4.2 8 L 8 4.2 M 8 5.4 L 10.6 8 L 8 10.6 L 5.4 8 L 8 5.4 D 8 8 2",
    [ICON_GO] = "M 3 8.5 L 12.5 8.5 M 9 5 L 12.5 8.5 L 9 12",
    [ICON_BUILD] = "M 8.1 1.5 L 14.5 7.9 L 11.1 11.3 L 4.7 4.9 L 8.1 1.5 M 7.9 8.1 L 2.5 13.5",
    [ICON_REFERENCES] = "A 12 8 2 0 360 M 1.5 3 L 5 3 L 10 6.6 M 1.5 8 L 10 8 M 1.5 13 L 5 13 L 10 9.4",
    [ICON_CHECK] = "M 4 8.3 L 7 11.3 L 12.2 5",
    [ICON_FILTER] = "M 2.5 3.5 L 13.5 3.5 L 9.3 8.5 L 9.3 13 L 6.7 11.5 L 6.7 8.5 L 2.5 3.5",
    [ICON_DOWN] = "M 3.8 6 L 8 10.2 L 12.2 6",
};

static double to_segment(double px, double py, double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
    double t = len ? ((px - ax) * dx + (py - ay) * dy) / len : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypot(px - ax - t * dx, py - ay - t * dy);
}

typedef struct { double scale; int n; uint8_t *alpha; } mask; // n x n device pixels

static void cover(mask *m, double ax, double ay, double bx, double by, double radius) {
    for (int y = 0; y < m->n; y++) for (int x = 0; x < m->n; x++) {
        double d = to_segment((x + 0.5) / m->scale, (y + 0.5) / m->scale, ax, ay, bx, by);
        double a = 0.5 + (radius - d) * m->scale;
        uint8_t v = a <= 0 ? 0 : a >= 1 ? 255 : a * 255;
        if (v > m->alpha[y * m->n + x]) m->alpha[y * m->n + x] = v;
    }
}

static void rasterize(mask *m, const char *s, double scale) {
    double pen = 0.55, x = 0, y = 0, a, b, c, d, e;
    int used;
    m->scale = scale;
    m->n = ceil(ICON_SIZE * scale);
    free(m->alpha);
    m->alpha = calloc(m->n, m->n);
    for (char op; sscanf(s, " %c%n", &op, &used) == 1;) {
        s += used;
        if (op == 'A' && sscanf(s, "%lf %lf %lf %lf %lf%n", &a, &b, &c, &d, &e, &used) == 5) {
            for (int i = 0; i < 40; i++) {
                double p = (d + (e - d) * i / 40) * M_PI / 180, q = (d + (e - d) * (i + 1) / 40) * M_PI / 180;
                cover(m, a + c * cos(p), b + c * sin(p), a + c * cos(q), b + c * sin(q), pen);
            }
        } else if (op == 'D' && sscanf(s, "%lf %lf %lf%n", &a, &b, &c, &used) == 3) cover(m, a, b, a, b, c);
        else if (op == 'W' && sscanf(s, "%lf%n", &a, &used) == 1) pen = a;
        else if (sscanf(s, "%lf %lf%n", &a, &b, &used) == 2) {
            if (op == 'L') cover(m, x, y, a, b, pen);
            x = a;
            y = b;
        } else return;
        s += used;
    }
}

void icon(void *ctx, int id, double x, double y, uint32_t c) {
    static mask masks[NICONS];
    mask *m = &masks[id];
    double t[4], strength = (c >> 24) / 255.0;
    double scale = ctx_transform(ctx, t) && t[2] > 0.5 && t[2] < 8 ? t[2] : 1;
    if (!m->alpha || m->scale != scale) rasterize(m, shapes[id], scale);
    x = floor(x * scale + 0.5) / scale;
    y = floor(y * scale + 0.5) / scale;
    for (int row = 0; row < m->n; row++) for (int i = 0, j; i < m->n; i = j) {
        uint8_t *line = m->alpha + row * m->n, a = line[i];
        for (j = i + 1; j < m->n && line[j] == a; j++);
        if (a) fill(ctx, (rect){ x + i / scale, y + row / scale, x + j / scale, y + (row + 1) / scale }, with_alpha(c, a / 255.0 * strength));
    }
}
