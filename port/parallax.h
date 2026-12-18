/* parallax.h — multi-layer backgrounds behind the town and cavern.
 *
 * Presentation only.  Nothing here steps the simulation, reads input, or
 * advances the RNG.  Scroll is taken from the interpolated camera (the same
 * numbers the display lerp already computed) plus an autoscroll that uses
 * wall-clock time.  A scene change uses the new camera immediately.
 *
 * Art lives under the HD folder, not in this repository:
 *   parallax/town/<id>/layers.ini
 *   parallax/cave/<id>/layers.ini
 * <id> is the map index (0..9), the file stem (mrmp), the place name
 * (muralla), or "default".  A specific folder wins over default.  See
 * parallax_town() for the ten towns.  Shop-table ids are not folder names:
 * Felishika's Castle and Muralla Town both use shop id 1.
 *
 * The backdrop window is the same rectangle for every town.  Outdoor towns
 * (ympd) fill it with one mountain panorama.  Underground towns (ckpd) used
 * the top 16 source rows as the far strip and the lower 72 as the ceiling.
 * Both are replaced together.  The near strips at y142 and y150 stay on top.
 * With parallax_sky on (the default), town-tile pixels painted in the original
 * navy sky (RGB 0,0,125) are holes too, and the window runs through the last
 * tile row so the layers show between buildings.  Underground towns paint the
 * open cave below y 102 as palette black, so a whole 8x8 cell of palette 0 is
 * a hole there; a single black pixel in a wall is not.  A cavern layer shows
 * through an empty cell (ring value 0) and through black pixels that connect
 * to one.  Black dither inside a rock tile stays put.
 * Dialog, menu and message boxes clear their interior to that same colour 0.
 * parallax_protect_rect keeps those interiors the solid black the driver
 * painted; sky outside the box is still a hole.
 */
#ifndef ZEL_PARALLAX_H
#define ZEL_PARALLAX_H
#include <stdint.h>

#define PARALLAX_LAYERS 8
#define PARALLAX_TOWNS  10

/* Source pixels of the 320x200 MCGA frame. */
#define PARALLAX_SRC_X 48
#define PARALLAX_SRC_Y 14
#define PARALLAX_VIEW_W 224
/* Town backdrop: rows 14..101, the ympd panorama and the ckpd far strip plus
 * ceiling.  88 rows.  Near ground strips start at y142 and are not part of it. */
#define PARALLAX_TOWN_H 88
#define PARALLAX_TOWN_FAR_H 16     /* ckpd's far strip, the top of that window */
#define PARALLAX_TOWN_CEIL_H 72    /* ckpd's ceiling, y30..101 */
/* y14 through the last tile row (y141) when navy sky pixels are holes.
 * 128 source rows, 896x512 at 4x.  Stops at the near strips (y142). */
#define PARALLAX_TOWN_TILE_H 128
/* Cavern playfield: rows 14..157. */
#define PARALLAX_CAVE_H 144
#define PARALLAX_CAVE_COLS (PARALLAX_VIEW_W / 8)   /* 28: the empty-cell mask, one byte per cell */
#define PARALLAX_CAVE_ROWS (PARALLAX_CAVE_H / 8)   /* 18 */
#define PARALLAX_AUTHOR_SCALE 4    /* the scale layers.ini art is drawn at, unless scale= says otherwise */

enum { PARALLAX_NONE = 0, PARALLAX_TOWN = 1, PARALLAX_CAVE = 2 };
enum { PARALLAX_BLEND_NORMAL = 0, PARALLAX_BLEND_ADD = 1 };

typedef struct ParallaxTown {
    int index;                  /* 0 cmap .. 9 esmp */
    int shop_id;                /* map [C006]; castle and Muralla are both 1 */
    int underground;            /* town_flags bit 0: ckpd, not ympd */
    int width;                  /* map columns */
    const char *stem;           /* cmap, mrmp, ... */
    const char *name;           /* folder name: castle, muralla, ... */
    const char *title;          /* "Muralla Town" */
} ParallaxTown;

/* index 0..9, or -1. */
const ParallaxTown *parallax_town(int index);
/* stem or place name, case-insensitive.  NULL if it is not one of the ten. */
const ParallaxTown *parallax_town_by_name(const char *name);
/* Ground travel across the whole town: (width - 36) * 8 source pixels.
 * scroll_col runs 0 .. width-36.  A factor-1 layer that should not repeat
 * needs at least PARALLAX_VIEW_W + this many source pixels. */
int parallax_town_scroll_px(const ParallaxTown *t);

typedef struct ParallaxLayer {
    char file[256];
    double factor;              /* 0 = fixed to the screen, 1 = the ground's scroll */
    double factor_y;
    int y;                      /* output-pixel offset of the layer inside the window */
    int repeat_x;               /* 1 = tile horizontally */
    int repeat_y;               /* 1 = tile vertically.  Off by default. */
    /* Output pixels per second, added on top of the scroll.  Positive drifts
     * the layer left: parallax_png_x adds it, so the sample moves right
     * through the PNG and the picture slides the other way. */
    double autoscroll;
    int alpha;                  /* 0..255 */
    int blend;                  /* PARALLAX_BLEND_* */
    int author_scale;           /* PNG pixels per source pixel; default 4 */
    char path[512];             /* set at scan; pixels are read on first composite */
    uint8_t *rgba;
    int w, h;
} ParallaxLayer;

typedef struct ParallaxSet {
    int kind;                   /* PARALLAX_TOWN or PARALLAX_CAVE */
    char id[32];                /* the folder name it was loaded from */
    int n;
    ParallaxLayer layer[PARALLAX_LAYERS];
} ParallaxSet;

/* 1 when the original backdrop (and the far strip) should not be drawn.
 * Near strips and tiles are unaffected.  Off, or a set with no layers, keeps
 * the original picture. */
int  parallax_suppress(int enabled, int layers);

/* Parse a layers.ini body.  Layers are listed back to front, one [layer]
 * section each.  Returns the number of layers, or -1 if the text is empty
 * of sections.  Pixels are not loaded. */
int  parallax_parse(ParallaxSet *s, const char *text);

/* Give layer i pixels (copied).  w/h must be positive. */
int  parallax_layer_rgba(ParallaxSet *s, int i, const uint8_t *rgba, int w, int h);

void parallax_set_free(ParallaxSet *s);

/* Position in the layer's PNG, used for both axes.
 *   png = (view_local_out + cam_src * factor * present_scale + autoscroll * seconds)
 *         * author_scale / present_scale
 * Positive autoscroll drifts the picture left (the sample x increases).
 * repeat wraps into [0, layer_w).  Without repeat, a position outside the
 * image returns -1 (the caller leaves the pixel). */
double parallax_png_x(double view_local_out, double cam_src, double factor,
                      double autoscroll, double seconds,
                      int present_scale, int author_scale);
int    parallax_wrap(int x, int w);

/* Unwrapped ring cell.  `cell` is the wrapped coordinate (a map column, or
 * scroll_row & 63) and `period` is the ring length (the map width, or 64).
 * The first call stores `cell`.  Later calls add the shortest step, so the
 * cave's row seam (63 → 0) and MP21's column seam (last column → 0) advance
 * by one cell instead of jumping back to the start.  `*acc` is the running
 * unwrapped cell.  Returns it. */
int    parallax_unwrap(int *acc, int *prev, int *have, int cell, int period);

/* The camera a layer should follow.  A scene change returns curr, not a blend
 * of prev and curr.  Otherwise curr + (prev - curr) * (1 - alpha), the same
 * direction as the display lerp (alpha 0 is the previous camera). */
double parallax_camera(int prev_scene, int curr_scene, double prev_cam, double curr_cam, double alpha);

/* Load every parallax/<town|cave>/<id>/layers.ini under `root` (the HD folder).
 * A missing folder is not an error.  Specific ids replace a previous load of
 * the same id.  Layer PNGs are indexed (width and height from the header) and
 * decoded the first time they are drawn.  Returns how many sets were added. */
int  parallax_scan(const char *root);
void parallax_reset(void);
/* 1 = draw when a set exists (the default).  0 = never draw, original art stays. */
void parallax_set_enabled(int on);
int  parallax_enabled(void);
/* 1 (default) = town tiles painted navy (RGB 0,0,125) are holes, and the
 * town window is PARALLAX_TOWN_TILE_H rows.  0 = the 88-row panorama only. */
void parallax_set_sky(int on);
int  parallax_sky_on(void);
int  parallax_town_rows(void);
/* 1 when this indexed pixel is the navy sky and the option is on.
 * town_render writes a hole there so sprites drawn afterwards stay. */
int  parallax_punch_sky(uint8_t px);

/* The set for this town index or cave name (mp10), or the default set, or NULL.
 * A cave with no folder of its own uses that cavern's first map (MP21 and
 * MP2D both use MP20) before "default". */
const ParallaxSet *parallax_for_town(int index);
const ParallaxSet *parallax_for_cave(const char *map_name);

/* Remember the indexed frame the next composite should punch holes through.
 * kind is PARALLAX_TOWN or PARALLAX_CAVE.  cam_* are source pixels of the
 * visual camera (already interpolated, already snapped on a scene change).
 * The rectangle is in that frame's pixels.  A NULL indexed pointer disarms. */
void parallax_arm(const uint8_t *indexed, int sw, int sh, int kind, int scene,
                  double cam_x, double cam_y, double time_s,
                  int rx, int ry, int rw, int rh);
/* As parallax_arm for a cavern, chosen by the map's name ("MP10").  No set
 * disarms, so the black cells stay black.
 * `empty_cells` is PARALLAX_CAVE_ROWS by PARALLAX_CAVE_COLS, row-major, 1 where
 * the ring cell is 0.  A pixel of 0 is then a hole only in an empty cell, or
 * when black pixels connect it (4-connected, inside its own cell) to an
 * adjacent empty cell.  NULL keeps the old rule that every 0 is a hole.
 * cell_ox/oy is the smooth-scroll shift of those cells, in source pixels. */
void parallax_arm_cave(const uint8_t *indexed, int sw, int sh, const char *map_name,
                       double cam_x, double cam_y, double time_s,
                       int rx, int ry, int rw, int rh,
                       const uint8_t *empty_cells, int cell_ox, int cell_oy);
/* 1 while a town set is armed.  town_render reads this and skips the panorama
 * and the far strip.  The near strips are not its concern. */
int  parallax_hides_backdrop(void);

/* Paint armed layers into an output RGB buffer, only where the indexed pixel
 * is a hole (0) inside the window.  Returns rgb when there is nothing to do,
 * otherwise a buffer owned here.
 * A rectangle passed to parallax_protect_rect is not a hole, even where the
 * indexed pixel is 0.  vid_window uses that for the interior it clears.
 * parallax_arm and parallax_protect_reset drop the rectangles, so a new frame
 * starts clear and the draw that follows registers the boxes it paints. */
void parallax_protect_reset(void);
void parallax_protect_rect(int x, int y, int w, int h);
const uint8_t *parallax_composite(const uint8_t *rgb, int dw, int dh);

#endif
