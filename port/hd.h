/* hd.h — replacement art.
 *
 * At startup the port scans a user folder (hd/, mods/, --hd, the ini) for
 * PNGs named after the original cells.  While a frame is drawn, the renderer
 * records each cell it blits.  The presentation step enlarges the picture by
 * the art's scale, then samples each replacement once per output pixel, so a
 * 32x32 PNG on an 8x8 cell keeps its texels.  A fully transparent texel in a
 * masked cell does not claim that pixel, so whatever was drawn behind shows
 * through.  A sprite with no PNG still claims the pixels it drew.
 *
 * Nothing here runs unless a PNG was actually loaded, and the indexed
 * framebuffer the engine and `make verify` use is not modified.
 *
 * Naming (hex cell ids, lowercase):
 *   tiles/mpp1/cell_01.png .. tiles/mpp9, mppa, mppb     cavern tiles, cells 01..3F
 *   tiles/dchr/cell_40.png                               shared decoration cells
 *   hero/cell_0a.png                                     fman.grp cell, colour table 0
 *   hero/flash/cell_0a.png                               the same cell on table 3 (hit flash)
 *   enemy/bank00/cell_03.png                             ENP / boss bank index
 *   town/tiles/0/cell_01.png                             cpat/mpat/dpat
 *   town/npc/0/cell_01.png                               mman/cman
 *   town/hero/cell_01.png                                tman.grp
 *   town/strip/0/cell_00.png .. cell_0d.png              y142 near strip, 8 px slices
 *   town/strip/1/cell_00.png .. cell_0d.png              y150 near strip
 *   screen/frame.png                                     full 320x200 furniture (RGBA; keep the playfield transparent)
 *   mouth/roka.png                                       cave-mouth backdrop
 *   ui/encounter.png                                     the boss "!" card
 *
 * The hero key matches the PAL2BPP table index exactly.  Table 0 is
 * hero/cell_, table 3 is hero/flash/.  Tables 1 and 2 have no file, so those
 * frames keep the original pixels.  A hit-flash frame with no flash PNG does
 * not fall back onto the normal cell.  A strip slice that would be cut by
 * the 224 px window is not noted, so that edge stays the original graphic.
 * Any multiple of the original cell (8, 16, 32, ...) is accepted.  The scale
 * used for the whole picture is the largest one loaded, capped at 6. */
#ifndef ZEL_HD_H
#define ZEL_HD_H
#include <stdint.h>

enum {
    HD_TILE = 1,
    HD_DCHR,
    HD_HERO,
    HD_ENEMY,
    HD_TOWN_TILE,
    HD_TOWN_NPC,
    HD_TOWN_HERO,
    HD_SCREEN,
    HD_MOUTH,
    HD_ENCNT,
    HD_TOWN_STRIP,
    HD_EXTRA          /* port/extra.c: a = EXTRA_HD_*, b = the spell or weapon id */
};

int  hd_active(void);
/* 1 when a PNG for this key was registered (not necessarily decoded yet). */
int  hd_loaded(int kind, int a, int b);
void hd_reset(void);
/* Add every PNG under `dir`.  A missing directory is not an error (returns 0).
 * Filenames are indexed immediately; the PNG is decoded the first time a
 * frame samples it.  A valid hd/.cache.bin supplies the pixels in one read. */
int  hd_load(const char *dir);
/* 1 if the most recent hd_load copied pixels out of .cache.bin. */
int  hd_cache_hit(void);
/* PNG files inflated since that hd_load (lazy decodes included). */
int  hd_decode_count(void);
/* Register one image already decoded to RGBA.  The buffer is copied. */
void hd_add_rgba(int kind, int a, int b, const uint8_t *rgba, int w, int h, int logical_w);
/* Start a picture.  Notes from the previous picture are dropped, and so is
 * the playfield clip.  Call this for any frame that does not redraw the map
 * (a shop, an inn, the church, the status screen): the previous street's
 * notes would otherwise be painted on top of the new picture. */
void hd_begin(void);
/* `mask` is 64 bytes (row-major, 1 = this source pixel was drawn) for an
 * 8x8 cell, or NULL for a fully opaque rectangle.  w/h are source pixels. */
void hd_note(int kind, int a, int b, int x, int y, int w, int h, const uint8_t *mask);
/* As hd_note, plus a fractional source-pixel offset (the part the 8x8 blitter
 * could not place) and `sprite` (1 = a hero, enemy, shot or NPC, which an
 * integer upscaler may slide; 0 = a tile, which stays on the cell grid).
 * fx = fy = 0 and sprite = 0 is exactly hd_note. */
void hd_note_frac(int kind, int a, int b, int x, int y, int w, int h, const uint8_t *mask,
                  double fx, double fy, int sprite);
/* As hd_note_frac for an 8x8 blit.  `src` is the indexed colour that blit
 * wrote, one byte per mask bit.  The composite leaves a pixel alone when the
 * indexed frame no longer holds that colour, so a shop, a dialog or a
 * dissolve that drew over the cell is not covered by the cell's PNG. */
void hd_note_drawn(int kind, int a, int b, int x, int y, const uint8_t *mask, const uint8_t *src,
                   double fx, double fy, int sprite);
/* Playfield rectangle in the same source pixels as the notes (the stock
 * window is x 48..272, y 14..158).  Tile, sprite, strip and parallax output
 * is clipped to it after the fractional shift.  hd_begin clears it. */
void hd_set_clip(int x0, int y0, int x1, int y1);
/* Indexed frame the notes were drawn into.  NULL skips the colour check.
 * A size other than the composite's source size skips it too. */
void hd_bind_indexed(const uint8_t *fb, int w, int h);
/* The replacement scale (1 when nothing larger than the original was loaded). */
int  hd_scale(void);
/* Enlarge `rgb` by the art scale and paint the notes, one sample per output
 * pixel.  NULL when there is nothing to change (the caller keeps `rgb`).
 * The returned buffer lives until the next call and is owned here.  A note
 * with a fractional offset is painted `interp_output_shift(frac, scale)`
 * output pixels away from the snapped cell, then clipped to the playfield. */
const uint8_t *hd_composite(const uint8_t *rgb, int w, int h, int *ow, int *oh);
/* Slide sprite notes that the cell blitter snapped, by the fractional offset
 * times `scale` (the picture's output pixels per source pixel).  Notes an HD
 * image already placed are only moved by whatever that scale did not cover
 * (an upscaler after a 1x PNG, for example).  Tiles are left on the cell grid.
 * Returns `rgb` when nothing moves, otherwise a buffer owned here. */
const uint8_t *hd_subpix_nudge(const uint8_t *rgb, int w, int h, int scale);

#endif
