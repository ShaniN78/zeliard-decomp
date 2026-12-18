/* present.h — display filters for the SDL presentation path (issue #53).
 *
 * The engine's framebuffer is never touched: these are pure sampling choices
 * applied when a mode's RGB image is blitted to the window, so `make verify`
 * (which renders headlessly through video_to_rgb) cannot see them.  The three
 * filters differ only in how the source is sampled into the aspect-corrected
 * content rectangle:
 *
 *   integer  the largest integer multiple of the *source* framebuffer that
 *            fits the window, nearest-neighbour, centred -- a purist's uniform
 *            pixel grid.  This is the one filter that does not use the display
 *            aspect: 4:3 would need 200 -> 240, which is not an integer.
 *   sharp    an integer pre-scale of the source into an intermediate render
 *            target (nearest), then linear to the display rectangle; the
 *            "sharp-bilinear" most fidelity-first ports ship;
 *   smooth   plain linear sampling straight to the display rectangle;
 *   crt      sharp-bilinear, then a multiply overlay (SDL_BLENDMODE_MOD, so it
 *            needs nothing beyond SDL2's 2D renderer): one dark band between
 *            every pair of source scanlines plus a faint RGB aperture-grille
 *            tint, both computed by the pure functions below.
 *
 *   scanlines       sharp-bilinear plus the scanline bands only (no grille);
 *   soft-scanlines  smooth (plain linear) plus the same bands;
 *   crt-curved      the crt picture (sharp, bands, grille) rendered flat into an
 *            offscreen target, then warped through a subdivided mesh with
 *            SDL_RenderGeometry (SDL 2.0.18+: barrel distortion, black beyond
 *            the bowed edges) and darkened toward the corners by a vignette
 *            texture.  Without SDL_RenderGeometry it falls back to flat crt.
 *
 * The display size (dw x dh) is the aspect-corrected shape from
 * video_display_size(), or the framebuffer itself under `--aspect 1:1`.       */
#ifndef ZEL_PRESENT_H
#define ZEL_PRESENT_H
#include <stdint.h>

/* The cycle order (F3 / V): pixel-perfect, sharp-bilinear, smooth, then the
 * scanline family from plainest to most CRT-like. */
enum { FILTER_INTEGER = 0, FILTER_SHARP, FILTER_SMOOTH, FILTER_SCANLINES,
       FILTER_SOFT_SCANLINES, FILTER_CRT, FILTER_CRT_CURVED, FILTER_COUNT };

/* --filter spellings: integer | sharp | sharp-bilinear | smooth (soft, linear) |
 * scanlines | soft-scanlines | crt | crt-curved (curved).  -1 unknown. */
int         present_filter_by_name(const char *name);
const char *present_filter_name(int filter);   /* canonical spelling, e.g. "soft-scanlines" */

/* The rectangle the picture occupies inside a win_w x win_h window, in window
 * pixels, centred.  `sw`/`sh` is the source framebuffer, `dw`/`dh` the display
 * shape.  FILTER_INTEGER uses the largest integer multiple of sw x sh that
 * fits (falling back to a fit when the window is smaller than 1:1); the others
 * use the largest dw:dh box that fits. */
void present_content_rect(int filter, int win_w, int win_h,
                          int sw, int sh, int dw, int dh,
                          int *x, int *y, int *w, int *h);

/* The same, but with `top` set a window taller than wide puts the picture at
 * the top edge instead of the middle, which leaves the free space below it for
 * the touch controls (#54).  present_set_portrait_top() makes present_render()
 * use that. */
void present_content_rect_ex(int filter, int win_w, int win_h,
                             int sw, int sh, int dw, int dh, int top,
                             int *x, int *y, int *w, int *h);
void present_set_portrait_top(int on);

/* The integer pre-scale factor sharp-bilinear uses: floor of the scale from a
 * sw x sh source to the cw x ch content rectangle, at least 1. */
int  present_prescale(int cw, int ch, int sw, int sh);

/* The CRT overlay is a multiply mask over a cw x ch content rectangle that
 * shows a sw x sh source.  Scanline profile: the gain (0..255) of output row
 * `y` -- brightest (255) at the centre of each source line, darkest
 * (255 - PRESENT_CRT_SCAN_DARK) on the seam between two.  Flat 255 when a
 * source line gets fewer than 3 output rows (nothing to draw a gap with). */
#define PRESENT_CRT_SCAN_DARK 110
#define PRESENT_CRT_MASK_DARK 40
int      present_crt_row_gain(int y, int ch, int sh);
/* Aperture grille: gain of output column `x` for colour channel c (0 R, 1 G,
 * 2 B): 255 on its own stripe of the repeating R,G,B triad, 255 - MASK_DARK
 * elsewhere.  Flat 255 when a source pixel gets fewer than 3 output columns. */
int      present_crt_col_gain(int x, int c, int cw, int sw);
/* The combined multiply-mask pixel (0xAARRGGBB, alpha 255). */
uint32_t present_crt_mask(int x, int y, int cw, int ch, int sw, int sh);

/* Scanline-only multiply mask pixel (the bands without the grille). */
uint32_t present_scan_mask(int x, int y, int cw, int ch, int sw, int sh);

/* crt-curved geometry.  Barrel map from the flat picture (u,v in 0..1) to its
 * bowed position (x,y in 0..1): centre and edge midpoints stay put, corners
 * are pulled in, so the outline bulges outward at the middle of each side. */
#define PRESENT_CURVE_K 0.14f
void present_curve_map(float u, float v, float *x, float *y);
/* Vignette darkness (0 clear .. 255 black) at position u,v in 0..1. */
int  present_vignette_alpha(float u, float v);

/* Zoom (Z): a source rectangle that crops the decorative stone frame off the
 * in-game screens (cavern, town, shops, the status screen), leaving the
 * playfield and the HUD panel under it.  Presentation only: the engine
 * framebuffer is untouched, so every filter (crt-curved included) just samples
 * the sub-rectangle.  The rectangle is fixed on the 320x200 MCGA layout --
 * playfield x 48..271, y 14..157; HUD panel y 158..195 (rows 196..199 are
 * blank panel margin) -- and scales with the source for the 640-wide modes.  A source between 320 and
 * 640 wide is the wide cavern frame (#126, docs/WIDESCREEN.md): the stone sides keep 48 px each, so the
 * crop is x 48, w = sw - 96. */
#define PRESENT_ZOOM_X 48
#define PRESENT_ZOOM_Y 14
#define PRESENT_ZOOM_W 224
#define PRESENT_ZOOM_H 182
#define PRESENT_ZOOM_REF_W 320
#define PRESENT_ZOOM_REF_H 200
/* The crop rectangle in a sw x sh source (zero size if the source is empty).
 * `dash_rows` is a band already appended under a classic picture (0 leaves
 * the crop exactly as it was).  Zoom then keeps that band; the playfield
 * origin does not move.  Post-parallax overlays that belong on the playfield
 * pass 0 so a taller picture is not mistaken for a scaled one. */
static inline void present_overlay_box(int sw, int sh, int dash_rows,
                                       int *x, int *y, int *w, int *h)
{
    int rx = 0, ry = 0, rw = 0, rh = 0;
    int extra = dash_rows > 0 ? dash_rows : 0;
    int base = sh - extra;
    if (base < 1) { base = sh; extra = 0; }
    if (sw > 0 && base > 0) {
        ry = PRESENT_ZOOM_Y * base / PRESENT_ZOOM_REF_H;
        rh = (PRESENT_ZOOM_Y + PRESENT_ZOOM_H) * base / PRESENT_ZOOM_REF_H - ry;
        if (sw > PRESENT_ZOOM_REF_W && sw < 2 * PRESENT_ZOOM_REF_W) {
            /* a wide cavern frame (#126): the stone sides keep their 48 px */
            rx = PRESENT_ZOOM_X;
            rw = sw - 2 * PRESENT_ZOOM_X;
            ry = PRESENT_ZOOM_Y;
            rh = base - PRESENT_ZOOM_Y - (PRESENT_ZOOM_REF_H - PRESENT_ZOOM_Y - PRESENT_ZOOM_H);
        } else {
            rx = PRESENT_ZOOM_X * sw / PRESENT_ZOOM_REF_W;
            rw = (PRESENT_ZOOM_X + PRESENT_ZOOM_W) * sw / PRESENT_ZOOM_REF_W - rx;
        }
        if (extra > 0) {
            int bottom = ry + rh;
            int trim = base - bottom;
            if (trim < 0) trim = 0;
            rh += trim + extra;
            if (ry + rh > sh) rh = sh - ry;
            if (rh < 0) rh = 0;
        }
    }
    if (x) *x = rx;
    if (y) *y = ry;
    if (w) *w = rw;
    if (h) *h = rh;
}
static inline void present_overlay_safe(int sw, int sh, int *x, int *y, int *w, int *h)
{
    present_overlay_box(sw, sh, 0, x, y, w, h);
}
void present_zoom_rect(int sw, int sh, int *x, int *y, int *w, int *h);

/* The rectangle a post-parallax overlay must stay inside so zoom=1 still shows
 * all of it. It is the same crop present_zoom_rect hands the renderer: the
 * playfield and the HUD, with the decorative stone frame left outside. */
void present_overlay_rect(int sw, int sh, int *x, int *y, int *w, int *h);

/* One call that answers "where does the picture go, and which part of the
 * source is it": the content rectangle (as present_content_rect_ex, but of the
 * cropped picture when `zoom`) plus the source rectangle `sx,sy,sw_,sh_` it
 * shows (the whole source when !zoom).  Shared by the renderer and the touch
 * layout so both agree. */
void present_view(int filter, int win_w, int win_h, int sw, int sh, int dw, int dh,
                  int top, int zoom,
                  int *x, int *y, int *w, int *h,
                  int *sx, int *sy, int *sw_, int *sh_);
/* Zoom for the next present_render() calls (like present_set_portrait_top). */
void present_set_zoom(int on);
/* Rows of an opt-in dashboard already appended to the picture present_render
 * is about to show.  0 (the default) leaves the zoom crop unchanged. */
void present_set_dash_extra(int rows);

/* The source rectangle status icons and floating damage must stay inside.
 * It is the zoom=1 crop (present_zoom_rect): playfield and HUD, not the
 * stone frame that zoom throws away.  Cue painters clip to this so a cropped
 * view does not slice them. */
void present_cue_rect(int sw, int sh, int *x, int *y, int *w, int *h);

#ifdef HAVE_SDL
struct SDL_Renderer;
struct SDL_Texture;
/* Optional HUD drawn after the filtered blit, in the content rectangle.
 * That rectangle is the zoom=1 crop when zoom is on, so a bar placed inside
 * it cannot be covered by parallax (already in the texture) or clipped by
 * the crop.  src_* is the source rectangle actually shown (the crop, or the
 * whole picture).  NULL draws nothing. */
typedef void (*PresentHudFn)(struct SDL_Renderer *ren,
                             int dst_x, int dst_y, int dst_w, int dst_h,
                             int src_x, int src_y, int src_w, int src_h,
                             int full_w, int full_h);
void present_set_hud(PresentHudFn fn);
/* Blit `src` (a sw x sh texture already filled with this frame) to `ren`
 * through `filter`, into a dw x dh display shape.  Returns 0, or -1 with
 * SDL_GetError() set.  The intermediate render target sharp-bilinear needs is
 * owned here; present_shutdown() releases it. */
int  present_render(struct SDL_Renderer *ren, struct SDL_Texture *src,
                    int sw, int sh, int dw, int dh, int filter);
void present_shutdown(void);
#endif

#endif
