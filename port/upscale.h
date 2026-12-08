/* upscale.h — pixel-art upscalers for the presentation image.
 *
 * The engine framebuffer is never touched.  These run on the RGB picture after
 * the video driver, before it is fitted to the window (integer / sharp / smooth
 * / CRT stay in present.c and can be combined with an upscaler).  Logic timing
 * is unchanged: this is a sampling choice, like the display filters.
 *
 *   scale2x, scale3x   AdvMAME's exact neighbour rules
 *   hq2x               an HQ2x-style 2x blend (exact RGB equality, 3:1 mixes)
 *   xbr2               a 2x xBR-style diagonal edge rule
 *   xbr4               xbr2 applied twice
 *
 * Equality is exact RGB.  These palettes are flat colours; a YUV threshold
 * would only matter for already-filtered sources. */
#ifndef ZEL_UPSCALE_H
#define ZEL_UPSCALE_H
#include <stdint.h>

enum {
    UPSCALE_NONE = 0,
    UPSCALE_SCALE2X,
    UPSCALE_SCALE3X,
    UPSCALE_HQ2X,
    UPSCALE_XBR2,
    UPSCALE_XBR4,
    UPSCALE_COUNT
};

/* none | scale2x | scale3x | hq2x | hq | xbr2 | xbr | xbr4.  -1 unknown. */
int         upscale_by_name(const char *name);
const char *upscale_name(int id);
/* How many times larger the output is on each axis (1, 2, 3 or 4). */
int         upscale_factor(int id);

/* Returns a buffer owned by this module (valid until the next call), and the
 * output size.  NULL when `id` is none, the size is degenerate, or the result
 * would exceed the internal cap — the caller keeps the source picture. */
const uint8_t *upscale_apply(int id, const uint8_t *rgb, int w, int h, int *ow, int *oh);

#endif
