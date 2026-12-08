/* upscale.c — see upscale.h.  The scale2x / scale3x rules are the ones Andrea
 * Mazzoleni published for AdvMAME.  hq2x and xbr2 are original implementations
 * of those families' neighbour tests (not the hqx lookup tables or Hyllian's
 * shader source). */
#include "upscale.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static int name_eq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

int upscale_by_name(const char *name)
{
    if (!name || !name[0] || name_eq(name, "none") || name_eq(name, "off")) return UPSCALE_NONE;
    if (name_eq(name, "scale2x") || name_eq(name, "2x")) return UPSCALE_SCALE2X;
    if (name_eq(name, "scale3x") || name_eq(name, "3x")) return UPSCALE_SCALE3X;
    if (name_eq(name, "hq2x") || name_eq(name, "hq")) return UPSCALE_HQ2X;
    if (name_eq(name, "xbr2") || name_eq(name, "xbr")) return UPSCALE_XBR2;
    if (name_eq(name, "xbr4")) return UPSCALE_XBR4;
    return -1;
}

const char *upscale_name(int id)
{
    switch (id) {
    case UPSCALE_SCALE2X: return "scale2x";
    case UPSCALE_SCALE3X: return "scale3x";
    case UPSCALE_HQ2X:    return "hq2x";
    case UPSCALE_XBR2:    return "xbr2";
    case UPSCALE_XBR4:    return "xbr4";
    default:              return "none";
    }
}

int upscale_factor(int id)
{
    switch (id) {
    case UPSCALE_SCALE2X: case UPSCALE_HQ2X: case UPSCALE_XBR2: return 2;
    case UPSCALE_SCALE3X: return 3;
    case UPSCALE_XBR4:    return 4;
    default:              return 1;
    }
}

static uint32_t at(const uint8_t *rgb, int w, int h, int x, int y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= w) x = w - 1;
    if (y >= h) y = h - 1;
    const uint8_t *p = rgb + ((size_t)y * w + x) * 3;
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static void put(uint8_t *o, int ow, int x, int y, uint32_t c)
{
    uint8_t *p = o + ((size_t)y * ow + x) * 3;
    p[0] = (uint8_t)(c >> 16);
    p[1] = (uint8_t)(c >> 8);
    p[2] = (uint8_t)c;
}

static uint32_t mix(uint32_t a, uint32_t b, int wa, int wb)
{
    int t = wa + wb;
    int r = (((a >> 16) & 255) * wa + ((b >> 16) & 255) * wb) / t;
    int g = (((a >> 8) & 255) * wa + ((b >> 8) & 255) * wb) / t;
    int bl = ((a & 255) * wa + (b & 255) * wb) / t;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static void scale2x_buf(const uint8_t *rgb, int w, int h, uint8_t *o)
{
    int ow = w * 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t E = at(rgb, w, h, x, y);
            uint32_t B = at(rgb, w, h, x, y - 1);
            uint32_t D = at(rgb, w, h, x - 1, y);
            uint32_t F = at(rgb, w, h, x + 1, y);
            uint32_t H = at(rgb, w, h, x, y + 1);
            uint32_t e0 = E, e1 = E, e2 = E, e3 = E;
            if (B != H && D != F) {
                e0 = (D == B) ? D : E;
                e1 = (B == F) ? F : E;
                e2 = (D == H) ? D : E;
                e3 = (H == F) ? F : E;
            }
            put(o, ow, x * 2,     y * 2,     e0);
            put(o, ow, x * 2 + 1, y * 2,     e1);
            put(o, ow, x * 2,     y * 2 + 1, e2);
            put(o, ow, x * 2 + 1, y * 2 + 1, e3);
        }
    }
}

static void scale3x_buf(const uint8_t *rgb, int w, int h, uint8_t *o)
{
    int ow = w * 3;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t A = at(rgb, w, h, x - 1, y - 1);
            uint32_t B = at(rgb, w, h, x,     y - 1);
            uint32_t C = at(rgb, w, h, x + 1, y - 1);
            uint32_t D = at(rgb, w, h, x - 1, y);
            uint32_t E = at(rgb, w, h, x,     y);
            uint32_t F = at(rgb, w, h, x + 1, y);
            uint32_t G = at(rgb, w, h, x - 1, y + 1);
            uint32_t H = at(rgb, w, h, x,     y + 1);
            uint32_t I = at(rgb, w, h, x + 1, y + 1);
            uint32_t p[9];
            for (int k = 0; k < 9; k++) p[k] = E;
            if (B != H && D != F) {
                p[0] = (D == B) ? D : E;
                p[1] = ((D == B && E != C) || (B == F && E != A)) ? B : E;
                p[2] = (B == F) ? F : E;
                p[3] = ((D == B && E != G) || (D == H && E != A)) ? D : E;
                p[5] = ((B == F && E != I) || (H == F && E != C)) ? F : E;
                p[6] = (D == H) ? D : E;
                p[7] = ((D == H && E != I) || (H == F && E != G)) ? H : E;
                p[8] = (H == F) ? F : E;
            }
            for (int k = 0; k < 9; k++)
                put(o, ow, x * 3 + (k % 3), y * 3 + (k / 3), p[k]);
        }
    }
}

/* One corner of an HQ2x-style 2x block.  `n` and `w` are the orthogonal
 * neighbours (up and left for the top-left corner); `nw` is the diagonal. */
static uint32_t hq_corner(uint32_t e, uint32_t n, uint32_t w, uint32_t nw)
{
    int sn = n == e, sw = w == e, snw = nw == e;
    if (sn && sw) return snw ? e : mix(e, nw, 3, 1);
    if (sn) return mix(e, n, 3, 1);
    if (sw) return mix(e, w, 3, 1);
    return e;
}

static void hq2x_buf(const uint8_t *rgb, int w, int h, uint8_t *o)
{
    int ow = w * 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t A = at(rgb, w, h, x - 1, y - 1);
            uint32_t B = at(rgb, w, h, x,     y - 1);
            uint32_t C = at(rgb, w, h, x + 1, y - 1);
            uint32_t D = at(rgb, w, h, x - 1, y);
            uint32_t E = at(rgb, w, h, x,     y);
            uint32_t F = at(rgb, w, h, x + 1, y);
            uint32_t G = at(rgb, w, h, x - 1, y + 1);
            uint32_t H = at(rgb, w, h, x,     y + 1);
            uint32_t I = at(rgb, w, h, x + 1, y + 1);
            put(o, ow, x * 2,     y * 2,     hq_corner(E, B, D, A));
            put(o, ow, x * 2 + 1, y * 2,     hq_corner(E, B, F, C));
            put(o, ow, x * 2,     y * 2 + 1, hq_corner(E, H, D, G));
            put(o, ow, x * 2 + 1, y * 2 + 1, hq_corner(E, H, F, I));
        }
    }
}

/* Explicit corners, so the neighbour pairing stays obvious.
 * TL: same(B,D) && B!=F && D!=H, and a diagonal reason to blend. */
static uint32_t xbr_tl(uint32_t A, uint32_t B, uint32_t C, uint32_t D, uint32_t E,
                       uint32_t F, uint32_t G, uint32_t H)
{
    if (B == D && B != F && D != H &&
        (E == A || B == A || D == A || (E != C && E != G)))
        return mix(B, E, 3, 1);
    return E;
}
static uint32_t xbr_tr(uint32_t B, uint32_t C, uint32_t E, uint32_t F, uint32_t I,
                       uint32_t A, uint32_t D, uint32_t H)
{
    if (B == F && B != D && F != H &&
        (E == C || B == C || F == C || (E != A && E != I)))
        return mix(B, E, 3, 1);
    return E;
}
static uint32_t xbr_bl(uint32_t D, uint32_t E, uint32_t G, uint32_t H, uint32_t A,
                       uint32_t B, uint32_t F, uint32_t I)
{
    if (D == H && D != B && H != F &&
        (E == G || D == G || H == G || (E != A && E != I)))
        return mix(D, E, 3, 1);
    return E;
}
static uint32_t xbr_br(uint32_t E, uint32_t F, uint32_t H, uint32_t I, uint32_t C,
                       uint32_t B, uint32_t D, uint32_t G)
{
    if (F == H && F != B && H != D &&
        (E == I || F == I || H == I || (E != C && E != G)))
        return mix(F, E, 3, 1);
    return E;
}

static void xbr2_buf(const uint8_t *rgb, int w, int h, uint8_t *o)
{
    int ow = w * 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t A = at(rgb, w, h, x - 1, y - 1);
            uint32_t B = at(rgb, w, h, x,     y - 1);
            uint32_t C = at(rgb, w, h, x + 1, y - 1);
            uint32_t D = at(rgb, w, h, x - 1, y);
            uint32_t E = at(rgb, w, h, x,     y);
            uint32_t F = at(rgb, w, h, x + 1, y);
            uint32_t G = at(rgb, w, h, x - 1, y + 1);
            uint32_t H = at(rgb, w, h, x,     y + 1);
            uint32_t I = at(rgb, w, h, x + 1, y + 1);
            put(o, ow, x * 2,     y * 2,     xbr_tl(A, B, C, D, E, F, G, H));
            put(o, ow, x * 2 + 1, y * 2,     xbr_tr(B, C, E, F, I, A, D, H));
            put(o, ow, x * 2,     y * 2 + 1, xbr_bl(D, E, G, H, A, B, F, I));
            put(o, ow, x * 2 + 1, y * 2 + 1, xbr_br(E, F, H, I, C, B, D, G));
        }
    }
}

static uint8_t *grow(uint8_t **buf, size_t *cap, size_t need)
{
    if (*cap >= need) return *buf;
    uint8_t *n = (uint8_t *)realloc(*buf, need);
    if (!n) return NULL;
    *buf = n;
    *cap = need;
    return n;
}

static uint8_t *buf_a, *buf_b;
static size_t cap_a, cap_b;

const uint8_t *upscale_apply(int id, const uint8_t *rgb, int w, int h, int *ow, int *oh)
{
    if (ow) *ow = w;
    if (oh) *oh = h;
    if (!rgb || w <= 0 || h <= 0 || id <= UPSCALE_NONE || id >= UPSCALE_COUNT) return NULL;
    if ((long)w * upscale_factor(id) > 4096 || (long)h * upscale_factor(id) > 4096) return NULL;
    size_t need2 = (size_t)w * 2 * (size_t)h * 2 * 3;
    size_t need3 = (size_t)w * 3 * (size_t)h * 3 * 3;
    size_t need4 = (size_t)w * 4 * (size_t)h * 4 * 3;
    if (id == UPSCALE_SCALE3X) {
        if (!grow(&buf_a, &cap_a, need3)) return NULL;
        scale3x_buf(rgb, w, h, buf_a);
        if (ow) *ow = w * 3;
        if (oh) *oh = h * 3;
        return buf_a;
    }
    if (!grow(&buf_a, &cap_a, id == UPSCALE_XBR4 ? need4 : need2)) return NULL;
    if (id == UPSCALE_SCALE2X) scale2x_buf(rgb, w, h, buf_a);
    else if (id == UPSCALE_HQ2X) hq2x_buf(rgb, w, h, buf_a);
    else xbr2_buf(rgb, w, h, buf_a);          /* xbr2 and the first pass of xbr4 */
    if (id != UPSCALE_XBR4) {
        if (ow) *ow = w * 2;
        if (oh) *oh = h * 2;
        return buf_a;
    }
    if (!grow(&buf_b, &cap_b, need4)) return NULL;
    xbr2_buf(buf_a, w * 2, h * 2, buf_b);
    if (ow) *ow = w * 4;
    if (oh) *oh = h * 4;
    return buf_b;
}
