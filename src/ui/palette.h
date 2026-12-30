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
    uint32_t guide;            // indent lines
} palette;

extern uint32_t scheme_accent, scheme_match; // from the color scheme, 0 if unknown

uint32_t mix(uint32_t a, uint32_t b, double t); // opaque
double contrast(uint32_t a, uint32_t b);        // 1 to 21
palette palette_make(uint32_t bg, uint32_t fg);
