#include "drag.h"
#include "os.h"
#include "panes.h"

static struct { void *win; double x0, y0, x, y; int active, zone; void *over; rect aim; // aim: with ZONE_EXTRA
    skin k; char label[64]; } drag; // k: with a font if it is one of ours
drag_place drag_extra;
static const char *const sides[] = { "", "center", "left", "right", "top", "bottom" };

int drag_zone(rect r, double x, double y, rect *out) {
    *out = r;
    double fx = (x - r.l) / (r.r - r.l), fy = (y - r.t) / (r.b - r.t);
    double d[] = { fx, 1 - fx, fy, 1 - fy };
    int m = 0;
    for (int i = 1; i < 4; i++) if (d[i] < d[m]) m = i;
    if (d[m] > 0.25) return ZONE_CENTER;
    if (m == 0) out->r = (r.l + r.r) / 2;
    if (m == 1) out->l = (r.l + r.r) / 2;
    if (m == 2) out->b = (r.t + r.b) / 2;
    if (m == 3) out->t = (r.t + r.b) / 2;
    return ZONE_LEFT + m;
}

static int drop_zone(pane *p, double x, double y, rect *out) {
    rect r = p->r;
    r.t += p->tabs_h;
    if (r.r <= r.l || r.b <= r.t) return ZONE_NONE;
    *out = r;
    if (y < r.t) return drag.k.font ? ZONE_CENTER : ZONE_NONE; // Sublime handles its own tabs there
    return drag_zone(r, x, y, out);
}

// Center of a pane, as fractions of the editor area.
static void center(void *win, const pane *p, double c[2]) {
    rect a = p->r;
    for (int i = 0; i < npanes; i++) {
        rect r = panes[i].r;
        if (panes[i].win != win) continue;
        if (r.l < a.l) a.l = r.l;
        if (r.t < a.t) a.t = r.t;
        if (r.r > a.r) a.r = r.r;
        if (r.b > a.b) a.b = r.b;
    }
    c[0] = ((p->r.l + p->r.r) / 2 - a.l) / (a.r - a.l);
    c[1] = ((p->r.t + p->r.b) / 2 - a.t) / (a.b - a.t);
}

static int send_drop(void *win, const pane *src, const pane *dst, int zone) {
    double s[2], d[2];
    char msg[160];
    center(win, src, s);
    center(win, dst, d);
    return ipc_send(msg, snprintf(msg, sizeof msg, "drop %s %.4f %.4f %.4f %.4f", sides[zone], s[0], s[1], d[0], d[1]));
}

static void send_grab(void *win) {
    pane *src = pane_at(win, drag.x0, drag.y0);
    double s[2];
    char msg[80];
    if (!src) return;
    center(win, src, s);
    ipc_send(msg, snprintf(msg, sizeof msg, "grab %.4f %.4f", s[0], s[1]));
}

// Is there a tab at x, y (relative to ctl's parent)? Its close button does not
// count, nor do the other buttons in the tab bar: pressing those is no drag.
static int on_tab(char *ctl, double x, double y, int depth) {
    if (!is_control(ctl) || depth > 5) return 0;
    rect r = *bounds(ctl);
    if (x < r.l || x >= r.r || y < r.t || y >= r.b) return 0;
    x -= r.l;
    y -= r.t;
    int tab = is_tab(ctl);
    char *c = child(ctl);
    for (int i = 0; i < 1000 && is_control(c); i++, c = sibling(c)) {
        rect b = *bounds(c);
        if (tab && is_tab_close(c) && x >= b.l && x < b.r && y >= b.t && y < b.b) return 0;
        if (!tab && on_tab(c, x, y, depth + 1)) return 1;
    }
    return tab;
}

static void end_drag(void) {
    void *win = drag.zone ? drag.win : NULL;
    memset(&drag, 0, sizeof drag);
    if (win) repaint(win);
}

int drag_busy(void) { return drag.win != NULL; }

int drag_event(void *win, event *e) {
    int type = event_type(e);
    mouse_event m = event_mouse(e);
    if (type == EV_BUTTON && m.button == 1 && m.pressed) {
        pane *p = pane_at(win, m.x, m.y);
        end_drag();
        if (p && on_tab(pane_tabs(p->ctl), m.x - p->r.l, m.y - p->r.t, 0)) {
            drag.win = win;
            drag.x0 = m.x; drag.y0 = m.y;
        }
    } else if (type == EV_MOTION && drag.win == win) {
        double dx = m.x - drag.x0, dy = m.y - drag.y0;
        rect r;
        drag.x = m.x; drag.y = m.y;
        if (!drag.active && dx * dx + dy * dy > 64) { drag.active = 1; send_grab(win); }
        pane *p = drag.active ? pane_at(win, m.x, m.y) : NULL;
        int z = p ? drop_zone(p, m.x, m.y, &r) : ZONE_NONE;
        pane *from = drag.active ? pane_at(win, drag.x0, drag.y0) : NULL;
        if (from && drag_extra.over(win, from->ctl, m.x, m.y, &r)) z = ZONE_EXTRA;
        void *over = z && p ? p->ctl : NULL;
        if (z != ZONE_EXTRA) r = (rect){ 0 };
        if (z != drag.zone || over != drag.over || memcmp(&r, &drag.aim, sizeof r)) {
            drag.zone = z; drag.over = over; drag.aim = r;
            repaint(win);
        }
    } else if (type == EV_BUTTON && m.button == 1 && drag.win == win) {
        pane *src = pane_at(win, drag.x0, drag.y0);
        pane *dst = drag.zone == ZONE_EXTRA ? src : drag.zone ? pane_at(win, drag.x, drag.y) : NULL;
        int moved = drag.active, zone = drag.zone;
        double x0 = drag.x0, y0 = drag.y0;
        if (!src || !dst) {
            end_drag();
            int res = event_pass(win, e);
            if (moved) ipc_send("released", 8); // Sublime handled the drop itself
            return res;
        }
        pane s = *src, d = *dst;
        // Put the tab back where it came from instead of tearing it off.
        event_fake_motion(win, x0, y0);
        end_drag();
        int res = event_pass_at(win, e, x0, y0);
        if (zone == ZONE_EXTRA) drag_extra.drop(win, s.ctl);
        else if (!send_drop(win, &s, &d, zone)) fprintf(stderr, "[stmod] plugin not listening\n");
        return res;
    } else if (type == EV_CLOSED && drag.win == win) {
        memset(&drag, 0, sizeof drag); // window is gone, do not repaint it
    }
    return event_pass(win, e);
}

void drag_carry(void *win, double x, double y, skin k, const char *label, const rect *aim) {
    rect r;
    drag.win = win;
    drag.active = 1;
    drag.k = k;
    snprintf(drag.label, sizeof drag.label, "%s", label);
    drag.x = x; drag.y = y;
    pane *p = pane_at(win, x, y);
    drag.zone = aim ? ZONE_EXTRA : p ? drop_zone(p, x, y, &r) : ZONE_NONE;
    if (aim) drag.aim = *aim;
    repaint(win);
}

int drag_land(char *where, size_t size) {
    pane *p = drag.zone && drag.zone != ZONE_EXTRA ? pane_at(drag.win, drag.x, drag.y) : NULL;
    double c[2];
    if (p) {
        center(drag.win, p, c);
        snprintf(where, size, "%s %.4f %.4f", sides[drag.zone], c[0], c[1]);
    }
    void *win = drag.win;
    memset(&drag, 0, sizeof drag);
    if (win) repaint(win);
    return p != NULL;
}

void drag_draw(void *win, void *ctx) {
    rect r;
    if (!drag.active || drag.win != win) return;
    pane *p = pane_at(win, drag.x, drag.y);
    uint32_t tint = ((scheme_accent ? scheme_accent : 0xffff9a4c) & 0xffffff) | 0x60000000;
    if (drag.zone == ZONE_EXTRA) fill(ctx, drag.aim, tint);
    else if (p && drop_zone(p, drag.x, drag.y, &r)) fill(ctx, r, tint);
    if (!drag.k.font) return;
    run *g = shape(drag.k.font, drag.label);
    r = (rect){ drag.x + 12, drag.y + 8, drag.x + 32 + g->w, drag.y + 20 + g->h };
    fill(ctx, r, drag.k.c.border);
    fill(ctx, (rect){ r.l + 1, r.t + 1, r.r - 1, r.b - 1 }, drag.k.c.bg);
    text(ctx, drag.k.font, drag.label, r.l + 10, r.t + 6, drag.k.c.fg);
}
