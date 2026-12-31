#include "arena.h"
#include "palette.h"
#include "term.h"
#include <math.h>

term_look look;

typedef struct { void *font; double size; int style; } sized_font;
static sized_font fonts[64];
static int nfonts;

static void *font(double size, int style) {
    size = floor(size * 4 + 0.5) / 4;
    for (int i = 0; i < nfonts; i++) if (fonts[i].size == size && fonts[i].style == style) return fonts[i].font;
    if (nfonts == 64) return fonts[style].font;
    fonts[nfonts] = (sized_font){ font_load(look.face, size, style), size, style };
    return fonts[nfonts++].font;
}

int look_set(const char *msg) {
    unsigned c[9];
    int at = 0;
    double em;
    if (sscanf(msg, "%6x %6x %6x %6x %6x %6x %6x %6x %6x %lf %n", c, c + 1, c + 2, c + 3, c + 4, c + 5, c + 6, c + 7, c + 8, &em, &at) < 10 || !at) return 0;
    look = (term_look){ .bg = from_hex(c[0]), .fg = from_hex(c[1]), .cursor = from_hex(c[2]) };
    scheme_bg = look.bg;
    scheme_fg = look.fg;
    look.select = scheme_select ? scheme_select : mix(look.bg, look.fg, 0.25);
    snprintf(look.face, sizeof look.face, "%s", msg[at] ? msg + at : "monospace");
    int dark = contrast(look.bg, 0xffffffff) > contrast(look.bg, 0xff000000);
    look.ansi[0] = dark ? mix(look.bg, 0xff000000, 0.5) : 0xff000000;
    look.ansi[7] = dark ? look.fg : mix(look.bg, 0xff000000, 0.15);
    look.ansi[8] = readable(mix(look.bg, look.fg, 0.45), look.bg, 4);
    look.ansi[15] = dark ? mix(look.fg, 0xffffffff, 0.5) : 0xffffffff;
    for (int i = 1; i < 7; i++) {
        look.ansi[i] = from_hex(c[i + 2]);
        look.ansi[i + 8] = mix(look.ansi[i], dark ? 0xffffffff : 0xff000000, 0.18);
    }
    // The editor's sizes are in points of its own kind, so go by the width it gets.
    run *r = shape(font_load(look.face, 100, 0), "MMMMMMMMMM");
    if (r->w > 0) look.size = em * 1000 / r->w;
    nfonts = 0;
    for (int i = 0; i < 4; i++) font(look.size, i);
    r = shape(fonts[0].font, "MMMMMMMMMM");
    look.cell_w = fmax(1, floor(r->w / 10 + 0.5));
    look.cell_h = fmax(1, ceil(r->h));
    return 1;
}

static uint32_t pack(GhosttyColorRgb c) { return 0xff000000 | c.b << 16 | c.g << 8 | c.r; }

// One character, never wider than its cells: a fallback font that does not fit gets a smaller size.
static void put(void *ctx, const char *s, int style, rect cell, uint32_t color) {
    void *f = font(look.size, style);
    run *r = shape(f, s);
    double w = cell.r - cell.l, x = cell.l, y = cell.t;
    if (r->w > w + 1 && r->w > 0) {
        double k = w / r->w, base = r->h;
        f = font(fmax(look.size * k, 4), style);
        r = shape(f, s);
        y += floor((base - r->h) / 2);
    }
    if (r->w < w - 1) x += floor((w - r->w) / 2);
    text(ctx, f, s, x, y, color);
}

static void underline(void *ctx, int kind, rect r, uint32_t c) {
    double y = r.b - 2;
    if (kind == GHOSTTY_SGR_UNDERLINE_CURLY || kind == GHOSTTY_SGR_UNDERLINE_DOTTED || kind == GHOSTTY_SGR_UNDERLINE_DASHED) {
        int dash = kind == GHOSTTY_SGR_UNDERLINE_DASHED ? 4 : 2;
        for (double x = r.l; x < r.r; x += dash) {
            int odd = (int)((x - r.l) / dash) & 1;
            if (kind == GHOSTTY_SGR_UNDERLINE_CURLY) fill(ctx, (rect){ x, y - odd, fmin(x + dash, r.r), y + 1 - odd }, c);
            else if (!odd) fill(ctx, (rect){ x, y, fmin(x + dash - 1, r.r), y + 1 }, c);
        }
        return;
    }
    fill(ctx, (rect){ r.l, y, r.r, y + 1 }, c);
    if (kind == GHOSTTY_SGR_UNDERLINE_DOUBLE) fill(ctx, (rect){ r.l, y - 2, r.r, y - 1 }, c);
}

typedef struct { uint32_t fg, bg; int cells; } cell_look; // cells: 0 for the second half of a wide one

static void draw_cell(term *t, void *ctx, const cell_look *l, const GhosttyColorRgb *palette, rect r) {
    char s[256];
    GhosttyBuffer buf = { .ptr = (uint8_t *)s, .cap = sizeof s - 1 };
    GhosttyStyle st = GHOSTTY_INIT_SIZED(GhosttyStyle);
    bool styled = false;
    uint32_t first = 0, n = 0;
    ghostty_render_state_row_cells_get(t->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_HAS_STYLING, &styled);
    if (styled) ghostty_render_state_row_cells_get(t->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_STYLE, &st);
    if (st.invisible) return;
    if (!ghostty_render_state_row_cells_get(t->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_UTF8, &buf) && buf.len) {
        s[buf.len] = 0;
        GhosttyCell raw;
        ghostty_render_state_row_cells_get(t->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_LEN, &n);
        ghostty_render_state_row_cells_get(t->cells, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_RAW, &raw);
        if (n == 1) ghostty_cell_get(raw, GHOSTTY_CELL_DATA_CODEPOINT, &first);
        if (strcmp(s, " ") && !(first && glyph(ctx, first, r, l->fg)))
            put(ctx, s, (st.bold ? FONT_BOLD : 0) | (st.italic ? FONT_ITALIC : 0), r, l->fg);
    }
    if (!styled) return;
    if (st.underline) {
        uint32_t c = l->fg;
        if (st.underline_color.tag == GHOSTTY_STYLE_COLOR_RGB) c = pack(st.underline_color.value.rgb);
        if (st.underline_color.tag == GHOSTTY_STYLE_COLOR_PALETTE) c = pack(palette[st.underline_color.value.palette]);
        underline(ctx, st.underline, r, c);
    }
    double mid = r.t + floor((r.b - r.t) / 2);
    if (st.strikethrough) fill(ctx, (rect){ r.l, mid, r.r, mid + 1 }, l->fg);
    if (st.overline) fill(ctx, (rect){ r.l, r.t, r.r, r.t + 1 }, l->fg);
}

static cell_look look_of(term *t, const GhosttyRenderStateColors *c, int selected) {
    GhosttyColorRgb v;
    GhosttyCell raw;
    GhosttyCellWide wide = GHOSTTY_CELL_WIDE_NARROW;
    bool styled = false;
    cell_look l = { pack(c->foreground), pack(c->background), 1 };
    GhosttyRenderStateRowCells x = t->cells;
    ghostty_render_state_row_cells_get(x, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_RAW, &raw);
    ghostty_cell_get(raw, GHOSTTY_CELL_DATA_WIDE, &wide);
    l.cells = wide == GHOSTTY_CELL_WIDE_WIDE ? 2 : wide == GHOSTTY_CELL_WIDE_SPACER_TAIL ? 0 : 1;
    if (!ghostty_render_state_row_cells_get(x, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_BG_COLOR, &v)) l.bg = pack(v);
    if (!ghostty_render_state_row_cells_get(x, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_FG_COLOR, &v)) l.fg = pack(v);
    ghostty_render_state_row_cells_get(x, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_HAS_STYLING, &styled);
    if (styled) {
        GhosttyStyle st = GHOSTTY_INIT_SIZED(GhosttyStyle);
        ghostty_render_state_row_cells_get(x, GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_STYLE, &st);
        if (st.bold && st.fg_color.tag == GHOSTTY_STYLE_COLOR_PALETTE && st.fg_color.value.palette < 8) // bold black is how many print grey
            l.fg = pack(c->palette[st.fg_color.value.palette + 8]);
        if (st.inverse) { uint32_t f = l.fg; l.fg = l.bg; l.bg = f; }
        if (st.faint) l.fg = mix(l.fg, l.bg, 0.45);
    }
    if (selected) {
        l.bg = look.select;
        if (contrast(l.fg, l.bg) < 2) l.fg = look.fg;
    }
    return l;
}

void term_draw(term *t, void *ctx, rect r, int focused) {
    double x0 = r.l, y0 = r.t;
    int cols = (r.r - r.l) / look.cell_w, rows = (r.b - r.t) / look.cell_h; // what fits, see view_fit
    cell_look *row = NULL;
    int cap = 0;
    double cw = look.cell_w, ch = look.cell_h;
    GhosttyRenderStateColors c = GHOSTTY_INIT_SIZED(GhosttyRenderStateColors);
    GhosttyRenderStateCursor cur = GHOSTTY_INIT_SIZED(GhosttyRenderStateCursor);
    // In the middle of an update, show the previous frame again.
    if (!t->hold) ghostty_render_state_update(t->frame, t->vt);
    ghostty_render_state_get(t->frame, GHOSTTY_RENDER_STATE_DATA_COLORS, &c);
    ghostty_render_state_get(t->frame, GHOSTTY_RENDER_STATE_DATA_CURSOR, &cur);
    if (ghostty_render_state_get(t->frame, GHOSTTY_RENDER_STATE_DATA_ROW_ITERATOR, &t->rows)) return;
    uint32_t bg = pack(c.background);
    for (int y = 0; y < t->rows_n && y < rows && ghostty_render_state_row_iterator_next(t->rows); y++) {
        double top = y0 + y * ch;
        GhosttyRenderStateRowSelection sel = GHOSTTY_INIT_SIZED(GhosttyRenderStateRowSelection);
        int selected = !ghostty_render_state_row_get(t->rows, GHOSTTY_RENDER_STATE_ROW_DATA_SELECTION, &sel);
        if (ghostty_render_state_row_get(t->rows, GHOSTTY_RENDER_STATE_ROW_DATA_CELLS, &t->cells)) continue;
        int n = 0;
        while (ghostty_render_state_row_cells_next(t->cells)) {
            if (n == cap) { row = arena_grow(&scratch, row, cap * sizeof *row, (cap * 2 + 256) * sizeof *row); cap = cap * 2 + 256; }
            row[n] = look_of(t, &c, selected && n >= sel.start_x && n <= sel.end_x);
            if (!row[n].cells && n) row[n].bg = row[n - 1].bg;
            n++;
        }
        if (n > t->cols) n = t->cols;
        if (n > cols) n = cols;
        for (int i = 0, j; i < n; i = j) {
            for (j = i + 1; j < n && row[j].bg == row[i].bg; j++) {}
            if (row[i].bg != bg) fill(ctx, (rect){ x0 + i * cw, top, x0 + j * cw, top + ch }, row[i].bg);
        }
        int cx = cur.visible && cur.viewport_has_value && cur.viewport_y == y ? cur.viewport_x - (cur.wide_tail ? 1 : 0) : -1;
        if (cx >= 0 && cx < n) {
            uint32_t color = c.cursor_has_value ? pack(c.cursor) : pack(c.foreground);
            rect r = { x0 + cx * cw, top, x0 + (cx + (row[cx].cells == 2 ? 2 : 1)) * cw, top + ch };
            GhosttyRenderStateCursorVisualStyle style = focused ? cur.visual_style : GHOSTTY_RENDER_STATE_CURSOR_VISUAL_STYLE_BLOCK_HOLLOW;
            if (style == GHOSTTY_RENDER_STATE_CURSOR_VISUAL_STYLE_BAR) r.r = r.l + 2;
            if (style == GHOSTTY_RENDER_STATE_CURSOR_VISUAL_STYLE_UNDERLINE) r.t = r.b - 2;
            fill(ctx, r, color);
            if (style == GHOSTTY_RENDER_STATE_CURSOR_VISUAL_STYLE_BLOCK_HOLLOW)
                fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, row[cx].bg);
            if (style == GHOSTTY_RENDER_STATE_CURSOR_VISUAL_STYLE_BLOCK) row[cx].fg = row[cx].bg;
        }
        for (int i = 0; i < n; i++) {
            if (!row[i].cells || ghostty_render_state_row_cells_select(t->cells, i)) continue;
            draw_cell(t, ctx, &row[i], c.palette, (rect){ x0 + i * cw, top, x0 + (i + row[i].cells) * cw, top + ch });
        }
    }
}
