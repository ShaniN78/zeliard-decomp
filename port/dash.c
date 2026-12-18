/* dash.c — classic dashboard band for the opt-in HUD.  See dash.h. */
#include "dash.h"
#include "present.h"
#include "rpg.h"
#include "gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int dash_gameplay(int scene)
{
    return scene == DASH_SCENE_CAVE || scene == DASH_SCENE_TOWN;
}

static int want_band(const DashFlags *f)
{
    if (!f || !dash_gameplay(f->scene)) return 0;
    return f->hud_exp || f->stamina || f->elemental || f->bounty || f->puzzle;
}

static void rect_set(DashRect *r, int x, int y, int w, int h)
{
    r->x = x; r->y = y; r->w = w; r->h = h;
}

static void metrics(int sw, int sh, int *sx, int *sy, int *ho, int *hud_top)
{
    int wide = sw > PRESENT_ZOOM_REF_W && sw < 2 * PRESENT_ZOOM_REF_W;
    int xscale = 1, yscale = 1, origin = 0;
    if (wide) {
        origin = (sw - PRESENT_ZOOM_REF_W) / 2;
    } else if (sw >= PRESENT_ZOOM_REF_W && sw % PRESENT_ZOOM_REF_W == 0) {
        xscale = sw / PRESENT_ZOOM_REF_W;
        if (xscale > 0 && sh >= PRESENT_ZOOM_REF_H && sh % PRESENT_ZOOM_REF_H == 0
            && sh / PRESENT_ZOOM_REF_H == xscale)
            yscale = xscale;
    }
    if (xscale < 1) xscale = 1;
    if (yscale < 1) yscale = 1;
    *sx = xscale;
    *sy = yscale;
    *ho = origin;
    *hud_top = sh - 42 * yscale;
    if (*hud_top < 0) *hud_top = 0;
}

/* Classic gauges and the three equipment boxes, in a 320x200 picture.
 * Half-open and disjoint; the band starts on the blank margin under them. */
static const DashRect CLASSIC[7] = {
    { 84, 163, 100, 6 },   /* LIFE bar */
    { 51, 174, 136, 10 },  /* PLACE / ENEMY */
    { 51, 186,  66, 10 },  /* GOLD */
    { 121, 186, 66, 10 },  /* ALMAS */
    { 192, 171, 20, 18 },  /* sword */
    { 222, 164, 16, 16 },  /* magic */
    { 250, 164, 16, 16 },  /* shield */
};

void dash_layout(int sw, int sh, const DashFlags *flags, DashLayout *out)
{
    int sx, sy, ho, hud_top;
    memset(out, 0, sizeof *out);
    if (sw < 8 || sh < 8) return;
    metrics(sw, sh, &sx, &sy, &ho, &hud_top);
    out->sw = sw;
    out->sh = sh;
    out->sx = sx;
    out->sy = sy;
    out->active = want_band(flags);
    out->extra = out->active ? DASH_EXTRA * sy : 0;
    out->out_w = sw;
    out->out_h = sh + out->extra;
    rect_set(&out->full, 0, 0, out->out_w, out->out_h);
    {
        int zx, zy, zw, zh;
        present_overlay_box(out->out_w, out->out_h, out->extra, &zx, &zy, &zw, &zh);
        rect_set(&out->zoom, zx, zy, zw, zh);
    }
    {
        int py = PRESENT_ZOOM_Y * sy;
        if (py > hud_top) py = hud_top;
        rect_set(&out->play, PRESENT_ZOOM_X * sx + ho, py,
                 PRESENT_ZOOM_W * sx, hud_top - py);
        if (out->play.h < 0) out->play.h = 0;
    }
    for (int i = 0; i < 7; i++) {
        const DashRect *c = &CLASSIC[i];
        rect_set(&out->slot[i],
                 c->x * sx + ho,
                 hud_top + (c->y - 158) * sy,
                 c->w * sx,
                 c->h * sy);
    }
    if (!out->active) return;
    {
        int px = PRESENT_ZOOM_X * sx + ho;
        int py = sh;
        rect_set(&out->slot[DASH_STAM],   px +  4 * sx, py +  2 * sy, 106 * sx, 12 * sy);
        rect_set(&out->slot[DASH_EXP],    px + 114 * sx, py +  2 * sy, 106 * sx, 12 * sy);
        rect_set(&out->slot[DASH_BADGE],  px +  4 * sx, py + 16 * sy,  64 * sx, 10 * sy);
        rect_set(&out->slot[DASH_PROMPT], px + 72 * sx, py + 16 * sy, 148 * sx, 10 * sy);
    }
    if (!flags->stamina)  out->slot[DASH_STAM].w = 0;
    if (!flags->hud_exp)  out->slot[DASH_EXP].w = 0;
    if (!flags->elemental) out->slot[DASH_BADGE].w = 0;
    if (!flags->bounty && !flags->puzzle) out->slot[DASH_PROMPT].w = 0;
}

int dash_stam_bar(const DashLayout *L, DashRect *bar)
{
    if (!L || !bar) return 0;
    const DashRect *s = &L->slot[DASH_STAM];
    int sx = L->sx > 0 ? L->sx : 1;
    int sy = L->sy > 0 ? L->sy : 1;
    if (s->w <= 0 || s->h <= 0) return 0;
    int pip = 3 * (6 * sy) + 2 * sx;
    int gap = 2 * sx;
    int bw = s->w - 26 * sx - gap - pip;
    if (bw < 8 * sx) bw = 8 * sx;
    rect_set(bar, s->x + 26 * sx, s->y + 3 * sy, bw, 6 * sy);
    return 1;
}

static int positive(const DashRect *r)
{
    return r->w > 0 && r->h > 0;
}

static int overlaps(const DashRect *a, const DashRect *b)
{
    if (!positive(a) || !positive(b)) return 0;
    return a->x < b->x + b->w && b->x < a->x + a->w
        && a->y < b->y + b->h && b->y < a->y + a->h;
}

static int inside(const DashRect *a, const DashRect *b)
{
    if (!positive(a)) return 1;
    if (!positive(b)) return 0;
    return a->x >= b->x && a->y >= b->y
        && a->x + a->w <= b->x + b->w
        && a->y + a->h <= b->y + b->h;
}

int dash_layout_clear(const DashLayout *L)
{
    if (!L || L->sw < 8 || L->sh < 8) return 0;
    if (L->active) {
        if (L->extra <= 0 || L->out_h != L->sh + L->extra || L->out_w != L->sw) return 0;
    } else {
        if (L->extra != 0 || L->out_h != L->sh || L->out_w != L->sw) return 0;
        for (int i = DASH_STAM; i <= DASH_PROMPT; i++)
            if (L->slot[i].w != 0 || L->slot[i].h != 0) return 0;
    }
    for (int i = 0; i < DASH_NSLOT; i++) {
        if (!positive(&L->slot[i])) continue;
        if (!inside(&L->slot[i], &L->full) || !inside(&L->slot[i], &L->zoom)) return 0;
        if (i >= DASH_STAM && overlaps(&L->slot[i], &L->play)) return 0;
        for (int j = i + 1; j < DASH_NSLOT; j++)
            if (overlaps(&L->slot[i], &L->slot[j])) return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- paint */

static void blend(uint8_t *p, int r, int g, int b)
{
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
}

static void fill_rect(uint8_t *px, int w, int h, int x, int y, int rw, int rh,
                      int r, int g, int b)
{
    if (rw <= 0 || rh <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + rw, y1 = y + rh;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++)
            blend(px + ((size_t)yy * (size_t)w + xx) * 3, r, g, b);
}

static void stroke_rect(uint8_t *px, int w, int h, int x, int y, int rw, int rh,
                        int t, int r, int g, int b)
{
    fill_rect(px, w, h, x, y, rw, t, r, g, b);
    fill_rect(px, w, h, x, y + rh - t, rw, t, r, g, b);
    fill_rect(px, w, h, x, y, t, rh, r, g, b);
    fill_rect(px, w, h, x + rw - t, y, t, rh, r, g, b);
}

static int canvas_scale(const DashLayout *L)
{
    return (L->sx == L->sy && L->sx > 0) ? L->sx : 1;
}

static void label(uint8_t *px, int w, int h, const DashLayout *L,
                  int x, int y, const char *s, int r, int g, int b)
{
    int sc = canvas_scale(L);
    RpgCanvas cv = { px, w, h, sc };
    rpg_canvas_text(&cv, x / sc, y / sc, s, r, g, b);
}

const uint8_t *dash_compose(const uint8_t *rgb, int w, int h,
                            const DashFlags *flags, const DashPaint *paint,
                            int *out_w, int *out_h)
{
    DashLayout L;
    dash_layout(w, h, flags, &L);
    if (out_w) *out_w = L.active ? L.out_w : w;
    if (out_h) *out_h = L.active ? L.out_h : h;
    if (!rgb || w < 1 || h < 1 || !L.active) return rgb;

    size_t n = (size_t)L.out_w * (size_t)L.out_h * 3;
    if (n / 3 != (size_t)L.out_w * (size_t)L.out_h) return rgb;
    static uint8_t *buf;
    static size_t cap;
    if (n > cap) {
        uint8_t *p = (uint8_t *)realloc(buf, n);
        if (!p) return rgb;
        buf = p;
        cap = n;
    }
    memset(buf, 0, n);
    for (int y = 0; y < h && y < L.out_h; y++)
        memcpy(buf + (size_t)y * (size_t)L.out_w * 3, rgb + (size_t)y * (size_t)w * 3,
               (size_t)w * 3);

    gfx_pal_init();
    const uint8_t *navy = PAL_RGB[0x05];
    const uint8_t *life = PAL_RGB[0x1B];
    const uint8_t *lip  = PAL_RGB[0x2D];
    int sx = L.sx, sy = L.sy;
    int ho = 0;
    int hud_top = 0;
    metrics(w, h, &sx, &sy, &ho, &hud_top);
    int panel_x = PRESENT_ZOOM_X * sx + ho;
    int panel_w = PRESENT_ZOOM_W * sx;
    int band_y = hud_top + 38 * sy;
    if (band_y < 0) band_y = 0;
    if (band_y > L.out_h) band_y = L.out_h;

    for (int y = h; y < L.out_h; y++) {
        const uint8_t *src = buf + ((size_t)(h - 1) * (size_t)L.out_w) * 3;
        uint8_t *dst = buf + ((size_t)y * (size_t)L.out_w) * 3;
        memcpy(dst, src, (size_t)L.out_w * 3);
    }
    fill_rect(buf, L.out_w, L.out_h, panel_x, band_y, panel_w, L.out_h - band_y, 0, 0, 0);
    stroke_rect(buf, L.out_w, L.out_h, panel_x, band_y, panel_w, L.out_h - band_y,
                sy > 0 ? sy : 1, 196, 164, 90);

    if (flags->stamina && L.slot[DASH_STAM].w > 0) {
        DashRect bar;
        int fr = paint ? paint->stam_r : life[0];
        int fg = paint ? paint->stam_g : life[1];
        int fb = paint ? paint->stam_b : life[2];
        int fill = paint ? paint->stam_fill : 100;
        int pips = paint ? paint->pips : 0;
        if (fill < 0) fill = 0;
        if (fill > 100) fill = 100;
        if (pips < 0) pips = 0;
        if (pips > 3) pips = 3;
        label(buf, L.out_w, L.out_h, &L, L.slot[DASH_STAM].x + sx, L.slot[DASH_STAM].y + sy,
              "STAM", life[0], life[1], life[2]);
        if (dash_stam_bar(&L, &bar)) {
            int fw = bar.w * fill / 100;
            fill_rect(buf, L.out_w, L.out_h, bar.x, bar.y, bar.w, bar.h, navy[0], navy[1], navy[2]);
            if (fw > 0)
                fill_rect(buf, L.out_w, L.out_h, bar.x, bar.y, fw, bar.h, fr, fg, fb);
            if (bar.y + bar.h < L.out_h)
                fill_rect(buf, L.out_w, L.out_h, bar.x, bar.y + bar.h, bar.w, sy, lip[0], lip[1], lip[2]);
            int ph = bar.h;
            int px0 = bar.x + bar.w + 2 * sx;
            for (int i = 0; i < 3; i++) {
                int on = i < pips;
                fill_rect(buf, L.out_w, L.out_h, px0 + i * (ph + sx), bar.y, ph, ph,
                          on ? 240 : 50, on ? 200 : 50, on ? 80 : 60);
            }
        }
    }

    if (flags->hud_exp && L.slot[DASH_EXP].w > 0) {
        char line[16];
        int level = paint ? paint->level : 1;
        unsigned exp = paint ? paint->exp : 0;
        unsigned need = paint ? paint->need : 0;
        int ready = paint && paint->ready;
        if (level < 0) level = 0;
        snprintf(line, sizeof line, "LV%d", level);
        label(buf, L.out_w, L.out_h, &L, L.slot[DASH_EXP].x + sx, L.slot[DASH_EXP].y + sy,
              line, ready ? 140 : life[0], ready ? 214 : life[1], ready ? 150 : life[2]);
        {
            int bx = L.slot[DASH_EXP].x + 26 * sx;
            int by = L.slot[DASH_EXP].y + 3 * sy;
            int bw = L.slot[DASH_EXP].w - 30 * sx;
            int bh = 6 * sy;
            int pct = (need > 0) ? (int)((unsigned long)exp * 100 / need) : 0;
            int fr, fg, fb;
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            if (bw < 8 * sx) bw = 8 * sx;
            if (ready) { fr = life[0]; fg = life[1]; fb = life[2]; }
            else { fr = 232; fg = 180; fb = 48; }
            fill_rect(buf, L.out_w, L.out_h, bx, by, bw, bh, navy[0], navy[1], navy[2]);
            if (pct > 0)
                fill_rect(buf, L.out_w, L.out_h, bx, by, bw * pct / 100, bh, fr, fg, fb);
            fill_rect(buf, L.out_w, L.out_h, bx, by + bh, bw, sy, lip[0], lip[1], lip[2]);
        }
    }

    if (flags->elemental && L.slot[DASH_BADGE].w > 0) {
        static const int COL[4][3] = {
            { 255, 70, 30 }, { 140, 210, 255 }, { 255, 240, 80 }, { 90, 200, 50 }
        };
        int on[4] = {
            paint && paint->burn, paint && paint->freeze,
            paint && paint->shock, paint && paint->poison
        };
        int bw = 12 * sx, bh = 8 * sy, gap = 4 * sx;
        int x0 = L.slot[DASH_BADGE].x + sx;
        int y0 = L.slot[DASH_BADGE].y + sy;
        for (int i = 0; i < 4; i++) {
            int r = on[i] ? COL[i][0] : 36;
            int g = on[i] ? COL[i][1] : 40;
            int b = on[i] ? COL[i][2] : 52;
            fill_rect(buf, L.out_w, L.out_h, x0 + i * (bw + gap), y0, bw, bh, r, g, b);
        }
    }

    if ((flags->bounty || flags->puzzle) && L.slot[DASH_PROMPT].w > 0
        && paint && paint->prompt && paint->prompt[0]) {
        int sc = canvas_scale(&L);
        int max_w = L.slot[DASH_PROMPT].w / sc - 2;
        RpgCanvas cv = { buf, L.out_w, L.out_h, sc };
        if (max_w < 6) max_w = 6;
        rpg_canvas_text_fit(&cv, L.slot[DASH_PROMPT].x / sc + 1, L.slot[DASH_PROMPT].y / sc + 1,
                            max_w, paint->prompt, 232, 206, 130);
    }
    (void)paint;
    return buf;
}
