#include "term.h"
#include <math.h>

// Lines from U+2500: weight to the left, right, up and down. 1 light, 2 heavy, 3 double.
static const char lines[128][5] = {
    "1100","2200","0011","0022","","","","","","","","", "0101","0201","0102","0202", // 2500
    "1001","2001","1002","2002","0110","0210","0120","0220","1010","2010","1020","2020","0111","0211","0121","0112", // 2510
    "0122","0221","0212","0222","1011","2011","1021","1012","1022","2021","2012","2022","1101","2101","1201","2201", // 2520
    "1102","2102","1202","2202","1110","2110","1210","2210","1120","2120","1220","2220","1111","2111","1211","2211", // 2530
    "1121","1112","1122","2121","1221","2112","1212","2221","2212","2122","1222","2222","","","","", // 2540
    "3300","0033","0301","0103","0303","3001","1003","3003","0310","0130","0330","3010","1030","3030","0311","0133", // 2550
    "0333","3011","1033","3033","3301","1103","3303","3310","1130","3330","3311","1133","3333","","","", // 2560
    "","","","","1000","0010","0100","0001","2000","0020","0200","0002","1200","0012","2100","0021", // 2570
};

typedef struct { void *ctx; uint32_t color; double cx, cy; rect cell; } pen;

// A bar from `start` past the center to the edge on one side, `off` to the side of the middle.
static void bar(pen *p, int side, double start, double off, double w) {
    rect r = p->cell;
    double a = floor((side < 2 ? p->cy : p->cx) + off - w / 2 + 0.5);
    if (side < 2) { r.t = a; r.b = a + w; } else { r.l = a; r.r = a + w; }
    if (side == 0) r.r = p->cx - start;
    if (side == 1) r.l = p->cx + start;
    if (side == 2) r.b = p->cy - start;
    if (side == 3) r.t = p->cy + start;
    fill(p->ctx, r, p->color);
}

static void line(pen *p, const char *s, double thin) {
    double gap = thin + 1; // from the middle to each line of a double one
    for (int i = 0; i < 4; i++) {
        int w = s[i] - '0', other = s[i ^ 1] - '0', up = s[i < 2 ? 2 : 0] - '0', down = s[i < 2 ? 3 : 1] - '0';
        if (!w) continue;
        if (w < 3) {
            double cross = fmax(up == 2 || down == 2 ? thin * 2 : thin, thin), start = -cross / 2;
            if (up == 3 || down == 3) start = other ? 0 : up == down ? gap - thin / 2 : -gap - thin / 2;
            bar(p, i, start, 0, thin * w);
            continue;
        }
        for (int k = 0; k < 2; k++) { // the line on the side of `up`, then of `down`
            int near = k ? down : up, far = k ? up : down;
            double start = near == 3 ? gap - thin / 2 : far == 3 && !other ? -gap - thin / 2 : 0;
            bar(p, i, start, k ? gap : -gap, thin);
        }
    }
}

// Rounded corners, as pixels of varying strength.
static void corner(pen *p, int dx, int dy, double thin) {
    rect c = p->cell;
    double x0 = floor(p->cx - thin / 2 + 0.5) + thin / 2, y0 = floor(p->cy - thin / 2 + 0.5) + thin / 2;
    double r = floor(fmin(c.r - c.l, c.b - c.t) / 2), ox = x0 + dx * r, oy = y0 + dy * r;
    for (double y = floor(fmin(oy, y0 - 1)); y < fmax(oy, y0 + 1); y++) for (double x = floor(fmin(ox, x0 - 1)); x < fmax(ox, x0 + 1); x++) {
        double a = thin / 2 + 0.5 - fabs(hypot(x + 0.5 - ox, y + 0.5 - oy) - r);
        if ((x + 0.5 - ox) * dx > 0 || (y + 0.5 - oy) * dy > 0) continue; // the straight parts
        if (a > 0) fill(p->ctx, (rect){ x, y, x + 1, y + 1 }, with_alpha(p->color, fmin(a, 1)));
    }
    rect v = { x0 - thin / 2, dy > 0 ? floor(oy) : c.t, x0 + thin / 2, dy > 0 ? c.b : ceil(oy) };
    rect h = { dx > 0 ? floor(ox) : c.l, y0 - thin / 2, dx > 0 ? c.r : ceil(ox), y0 + thin / 2 };
    if (v.b > v.t) fill(p->ctx, v, p->color);
    if (h.r > h.l) fill(p->ctx, h, p->color);
}

static int block(void *ctx, uint32_t c, rect r, uint32_t color) {
    static const uint8_t quarters[] = { 4, 8, 1, 13, 9, 7, 11, 2, 6, 14 }; // from U+2596: 1 top left, 2 top right, 4, 8 below
    double w = r.r - r.l, h = r.b - r.t, mx = r.l + floor(w / 2 + 0.5), my = r.t + floor(h / 2 + 0.5);
    if (c == 0x2580) r.b = my;
    else if (c <= 0x2588) r.t = r.b - floor(h * (c - 0x2580) / 8 + 0.5);
    else if (c <= 0x258f) r.r = r.l + floor(w * (0x2590 - c) / 8 + 0.5);
    else if (c == 0x2590) r.l = mx;
    else if (c <= 0x2593) color = with_alpha(color, (c - 0x2590) / 4.0);
    else if (c == 0x2594) r.b = r.t + fmax(1, floor(h / 8));
    else if (c == 0x2595) r.l = r.r - fmax(1, floor(w / 8));
    else {
        int q = quarters[c - 0x2596];
        if (q & 1) fill(ctx, (rect){ r.l, r.t, mx, my }, color);
        if (q & 2) fill(ctx, (rect){ mx, r.t, r.r, my }, color);
        if (q & 4) fill(ctx, (rect){ r.l, my, mx, r.b }, color);
        if (q & 8) fill(ctx, (rect){ mx, my, r.r, r.b }, color);
        return 1;
    }
    fill(ctx, r, color);
    return 1;
}

static int arrow(void *ctx, int left, rect r, uint32_t color) { // Powerline's solid triangles
    double w = r.r - r.l, half = (r.b - r.t) / 2;
    for (double y = r.t; y < r.b; y++) {
        double len = w * (1 - fabs(y + 0.5 - r.t - half) / half), whole = floor(len);
        fill(ctx, left ? (rect){ r.r - whole, y, r.r, y + 1 } : (rect){ r.l, y, r.l + whole, y + 1 }, color);
        double x = left ? r.r - whole - 1 : r.l + whole;
        if (whole < w) fill(ctx, (rect){ x, y, x + 1, y + 1 }, with_alpha(color, len - whole));
    }
    return 1;
}

int glyph(void *ctx, uint32_t c, rect cell, uint32_t color) {
    if (c == 0xe0b0 || c == 0xe0b2) return arrow(ctx, c == 0xe0b2, cell, color);
    if (c < 0x2500 || c > 0x259f) return 0;
    if (c >= 0x2580) return block(ctx, c, cell, color);
    double w = cell.r - cell.l, h = cell.b - cell.t, thin = fmax(1, floor(w / 8 + 0.3));
    pen p = { ctx, color, cell.l + floor(w / 2), cell.t + floor(h / 2), cell };
    if (c >= 0x256d && c <= 0x2570) {
        corner(&p, c == 0x256d || c == 0x2570 ? 1 : -1, c <= 0x256e ? 1 : -1, thin);
        return 1;
    }
    if (!*lines[c - 0x2500]) return 0;
    line(&p, lines[c - 0x2500], thin);
    return 1;
}
