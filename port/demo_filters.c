/* demo_filters.c — synthetic before/after pictures for the remake's presentation
 * path.  The art is drawn here.  It is not from the game.
 *
 *   cc -std=c11 -O2 -DHAVE_SDL -I/usr/include/SDL2 -o demo_filters \
 *      demo_filters.c upscale.c png.c present.c -lSDL2 -lm
 *   ./demo_filters docs/remake
 */
#include "upscale.h"
#include "png.h"
#include "present.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 160
#define H 100

static void put(uint8_t *im, int x, int y, int r, int g, int b)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    uint8_t *p = im + ((size_t)y * W + x) * 3;
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
}

static void fill(uint8_t *im, int x0, int y0, int x1, int y1, int r, int g, int b)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) put(im, x, y, r, g, b);
}

static void scene(uint8_t *im)
{
    memset(im, 0, (size_t)W * H * 3);
    for (int y = 0; y < H; y++) {
        int r = 70 + y / 4, g = 120 + y / 5, b = 190 - y / 3;
        if (r > 255) r = 255; if (g > 255) g = 255; if (b < 40) b = 40;
        for (int x = 0; x < W; x++) put(im, x, y, r, g, b);
    }
    /* brick platform, 8px cells, a gap in the middle */
    for (int y = 72; y < H; y++) {
        for (int x = 0; x < W; x++) {
            if (x >= 64 && x < 88 && y < 88) continue;
            int brick = ((x / 8) + (y / 8)) & 1;
            int edge = (x % 8 == 0) || (y % 8 == 0);
            if (edge) put(im, x, y, 40, 24, 16);
            else if (brick) put(im, x, y, 170, 78, 40);
            else put(im, x, y, 140, 60, 30);
        }
    }
    /* a post and a coin, hard pixels */
    fill(im, 24, 40, 32, 72, 90, 90, 100);
    fill(im, 20, 36, 36, 42, 200, 180, 60);
    for (int y = 48; y < 60; y++)
        for (int x = 108; x < 120; x++) {
            int dx = x - 114, dy = y - 54;
            if (dx * dx + dy * dy <= 20) put(im, x, y, 240, 210, 40);
        }
    /* the "player": a 12x16 block figure standing on the bricks */
    fill(im, 48, 56, 60, 72, 220, 50, 60);     /* body */
    fill(im, 50, 48, 58, 56, 240, 200, 160);   /* head */
    fill(im, 51, 51, 57, 54, 30, 40, 80);      /* visor */
    fill(im, 46, 60, 48, 66, 220, 50, 60);
    fill(im, 60, 60, 62, 66, 220, 50, 60);
}

/* A replacement figure drawn at 4x into an already-scaled picture.
 * logical hero box is x 46..62, y 48..72. */
static void paint_override(uint8_t *im, int w, int h, int scale)
{
    int x0 = 46 * scale, y0 = 48 * scale, x1 = 62 * scale, y1 = 72 * scale;
    for (int y = y0; y < y1 && y < h; y++) {
        for (int x = x0; x < x1 && x < w; x++) {
            int lx = x - (54 * scale), ly = y - (60 * scale);
            /* cape */
            if (x < 50 * scale && y > 56 * scale) {
                uint8_t *p = im + ((size_t)y * w + x) * 3;
                p[0] = 120; p[1] = 30; p[2] = 40;
                continue;
            }
            int dx = x - (54 * scale), dy = y - (52 * scale);
            if (dx * dx + dy * dy < (5 * scale) * (5 * scale)) {
                uint8_t *p = im + ((size_t)y * w + x) * 3;
                int visor = dy > 0 && dy < scale;
                p[0] = visor ? 20 : 255;
                p[1] = visor ? 30 : 220;
                p[2] = visor ? 50 : 180;
                continue;
            }
            if (ly > -2 * scale && lx > -4 * scale && lx < 4 * scale) {
                uint8_t *p = im + ((size_t)y * w + x) * 3;
                p[0] = 240; p[1] = 120; p[2] = 40;
            }
        }
    }
}

static int save(const char *dir, const char *name, const uint8_t *rgb, int w, int h)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (png_write_rgb(path, rgb, w, h) != 0) { fprintf(stderr, "cannot write %s\n", path); return 1; }
    fprintf(stderr, "wrote %s (%dx%d)\n", path, w, h);
    return 0;
}

static void nearest(const uint8_t *src, int sw, int sh, uint8_t *dst, int n)
{
    int dw = sw * n, dh = sh * n;
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++)
            memcpy(dst + ((size_t)y * dw + x) * 3, src + ((size_t)(y / n) * sw + x / n) * 3, 3);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint8_t im[W * H * 3];
    scene(im);
    if (save(dir, "synthetic_original.png", im, W, H)) return 1;

    int ow, oh;
    const uint8_t *xbr = upscale_apply(UPSCALE_XBR2, im, W, H, &ow, &oh);
    if (!xbr || save(dir, "synthetic_xbr2.png", xbr, ow, oh)) return 1;
    const uint8_t *hq = upscale_apply(UPSCALE_HQ2X, im, W, H, &ow, &oh);
    if (!hq || save(dir, "synthetic_hq2x.png", hq, ow, oh)) return 1;
    const uint8_t *s2 = upscale_apply(UPSCALE_SCALE2X, im, W, H, &ow, &oh);
    if (!s2 || save(dir, "synthetic_scale2x.png", s2, ow, oh)) return 1;

    /* CRT: the port's own scanline + grille mask, over a 3x nearest picture. */
    int n = 3, cw = W * n, ch = H * n;
    uint8_t *big = malloc((size_t)cw * ch * 3);
    if (!big) return 1;
    nearest(im, W, H, big, n);
    for (int y = 0; y < ch; y++) {
        for (int x = 0; x < cw; x++) {
            uint32_t m = present_crt_mask(x, y, cw, ch, W, H);
            uint8_t *p = big + ((size_t)y * cw + x) * 3;
            p[0] = (uint8_t)(p[0] * ((m >> 16) & 255) / 255);
            p[1] = (uint8_t)(p[1] * ((m >> 8) & 255) / 255);
            p[2] = (uint8_t)(p[2] * (m & 255) / 255);
        }
    }
    int rc = save(dir, "synthetic_crt.png", big, cw, ch);

    nearest(im, W, H, big, n);
    paint_override(big, cw, ch, n);
    rc |= save(dir, "synthetic_override.png", big, cw, ch);
    free(big);
    return rc;
}
