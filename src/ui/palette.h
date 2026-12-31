// Colors for our own UI, derived from what the theme paints natively.
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t bg, fg, dim;      // side bar background, text, secondary text
    uint32_t field, border;    // input box
    uint32_t accent, on;       // focus and links; background of active toggles
    uint32_t row, hover, badge, match, select; // backgrounds behind fg text
    uint32_t removed, added;   // same, for replacements
    uint32_t git_changed, git_new, git_conflict;
    uint32_t guide, thumb;     // indent lines, scroll bars
} palette;
typedef struct { void *font; palette c; } skin;

// What the color scheme and the theme say; 0 if unknown.
extern uint32_t scheme_bg, scheme_fg, scheme_accent, scheme_match, scheme_select, scheme_red, scheme_green, scheme_yellow;
extern uint32_t theme_thumb; // of scroll bars; may be see-through

static inline uint32_t from_hex(uint32_t rrggbb) { return 0xff000000 | __builtin_bswap32(rrggbb << 8); }
uint32_t mix(uint32_t a, uint32_t b, double t); // opaque
uint32_t readable(uint32_t c, uint32_t bg, double want); // c, made lighter or darker if it has to be
double contrast(uint32_t a, uint32_t b);        // 1 to 21
palette palette_make(uint32_t bg, uint32_t fg);
