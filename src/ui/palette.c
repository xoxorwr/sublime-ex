#include "palette.h"

uint32_t scheme_bg, scheme_fg, scheme_accent, scheme_match, scheme_select, scheme_red, scheme_green, scheme_yellow, theme_thumb;

uint32_t mix(uint32_t a, uint32_t b, double t) {
    uint32_t out = 0xff000000;
    for (int i = 0; i < 24; i += 8)
        out |= (uint32_t)((a >> i & 255) * (1 - t) + (b >> i & 255) * t + 0.5) << i;
    return out;
}

static double luminance(uint32_t c) { // squaring approximates sRGB decoding
    double r = (c & 255) / 255.0, g = (c >> 8 & 255) / 255.0, b = (c >> 16 & 255) / 255.0;
    return 0.2126 * r * r + 0.7152 * g * g + 0.0722 * b * b;
}

double contrast(uint32_t a, uint32_t b) {
    double x = luminance(a) + 0.05, y = luminance(b) + 0.05;
    return x > y ? x / y : y / x;
}

// Move c towards white or black until it can be read on bg.
uint32_t readable(uint32_t c, uint32_t bg, double want) {
    uint32_t end = contrast(0xffffffff, bg) > contrast(0xff000000, bg) ? 0xffffffff : 0xff000000;
    uint32_t out = mix(c, c, 0);
    for (int i = 1; i <= 20 && contrast(out, bg) < want; i++) out = mix(c, end, i / 20.0);
    return out;
}

// A background as close to t as possible that keeps fg readable.
static uint32_t behind(uint32_t bg, uint32_t tint, double t, uint32_t fg) {
    while (t > 0.05 && contrast(mix(bg, tint, t), fg) < 4) t -= 0.05;
    return mix(bg, tint, t);
}

static uint32_t or(uint32_t c, uint32_t other) { return c ? c : other; }

palette palette_make(uint32_t bg, uint32_t fg) {
    uint32_t red = or(scheme_red, 0xff4040d8), green = or(scheme_green, 0xff48a040), yellow = or(scheme_yellow, 0xff8dc0e2);
    palette p = { .bg = mix(bg, bg, 0) };
    p.fg = readable(fg, p.bg, 5.5);
    p.dim = readable(mix(p.fg, p.bg, 0.35), p.bg, 4);
    p.field = behind(p.bg, p.fg, 0.08, p.fg);
    p.border = mix(p.bg, p.fg, 0.35);
    p.accent = readable(or(scheme_accent, 0xffff9a4c), p.bg, 4);
    p.on = behind(p.bg, p.accent, 0.4, p.fg);
    p.row = behind(p.bg, p.fg, 0.16, p.fg);
    p.badge = behind(p.bg, p.fg, 0.2, p.fg);
    p.match = behind(p.bg, or(scheme_match, p.accent), 0.4, p.fg);
    p.select = behind(p.bg, p.accent, 0.45, p.fg);
    p.hover = behind(p.bg, p.fg, 0.08, p.fg);
    p.removed = behind(p.bg, red, 0.4, p.fg);
    p.added = behind(p.bg, green, 0.45, p.fg);
    p.git_changed = readable(yellow, p.bg, 4);
    p.git_new = readable(green, p.bg, 4);
    p.git_conflict = readable(red, p.bg, 4);
    p.guide = mix(p.bg, p.fg, 0.14);
    p.thumb = mix(p.bg, theme_thumb, (theme_thumb >> 24) / 255.0);
    if (contrast(p.thumb, p.bg) < 1.05) p.thumb = p.border; // made for another background
    return p;
}
