/* test_parallax.c — layer files, scroll math, and backdrop suppression.
 * Synthetic pixels only.  No game art. */
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "parallax.h"
#include "config.h"
#include "png.h"
#include "map.h"
#include "gfx.h"
#include "physics.h"
#include "interp.h"
#include "town.h"
#include "render.h"
#include "video.h"
#include "hd.h"

static int checks, failures;
static void ck(int ok, const char *fmt, ...)
{
    va_list ap; checks++;
    if (ok) return;
    failures++;
    printf("  FAIL ");
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    printf("\n");
}
static int near(double a, double b) { return fabs(a - b) < 1e-6; }

static void t_towns(void)
{
    printf("towns           ");
    ck(parallax_town(1) && !strcmp(parallax_town(1)->name, "muralla"), "index 1 is Muralla");
    ck(parallax_town(1)->stem && !strcmp(parallax_town(1)->stem, "mrmp"), "Muralla's file is mrmp");
    ck(parallax_town(0)->shop_id == 1 && parallax_town(1)->shop_id == 1,
       "the castle and Muralla share shop id 1, so folders use the map name");
    ck(parallax_town(2)->underground && !parallax_town(1)->underground, "Satono is underground, Muralla is not");
    ck(parallax_town_by_name("Muralla") == parallax_town(1), "the place name finds the town");
    ck(parallax_town_by_name("STMP") == parallax_town(2), "the file stem finds the town");
    ck(parallax_town_scroll_px(parallax_town(1)) == 179 * 8, "Muralla scrolls 179 columns, 1432 px");
    ck(parallax_town_scroll_px(parallax_town(8)) == (320 - 36) * 8, "Pureza is the longest town");
    ck(parallax_town_scroll_px(parallax_town(0)) == (114 - 36) * 8, "the castle scrolls 78 columns");
    ck(PARALLAX_VIEW_W == 224 && PARALLAX_TOWN_H == 88, "the town backdrop is 224x88");
    ck(PARALLAX_TOWN_FAR_H + PARALLAX_TOWN_CEIL_H == PARALLAX_TOWN_H, "the underground split adds up to 88");
    ck(PARALLAX_SRC_X * 4 == 192 && PARALLAX_SRC_Y * 4 == 56, "4x origin is (192, 56)");
    ck(PARALLAX_VIEW_W * 4 == 896 && PARALLAX_TOWN_H * 4 == 352, "4x town backdrop is 896x352");
    ck(PARALLAX_CAVE_H == 144 && PARALLAX_CAVE_H * 4 == 576, "4x cavern window is 896x576");
}

static void t_parse(void)
{
    printf("layers.ini      ");
    ParallaxSet s;
    memset(&s, 0, sizeof s);
    const char *text =
        "# back to front\n"
        "[layer]\n"
        "file = sky.png\n"
        "factor = 0\n"
        "factor_y = 0.25\n"
        "y = 8\n"
        "repeat_x = on\n"
        "repeat_y = on\n"
        "autoscroll = 12.5\n"
        "alpha = 0.5\n"
        "blend = add\n"
        "scale = 4\n"
        "\n"
        "[layer]\n"
        "file=hills.png\n"
        "factor=0.5\n"
        "repeat_x=off\n"
        "alpha=128\n";
    ck(parallax_parse(&s, text) == 2, "two layers, back to front (got %d)", s.n);
    ck(!strcmp(s.layer[0].file, "sky.png") && s.layer[0].factor == 0, "the far layer is first");
    ck(near(s.layer[0].factor_y, 0.25) && s.layer[0].y == 8, "factor_y and y");
    ck(s.layer[0].repeat_x == 1 && s.layer[0].repeat_y == 1 && near(s.layer[0].autoscroll, 12.5),
       "repeat and autoscroll");
    ck(s.layer[0].alpha == 128 && s.layer[0].blend == PARALLAX_BLEND_ADD, "alpha 0.5 and additive blend");
    ck(s.layer[0].author_scale == 4, "scale 4");
    ck(near(s.layer[1].factor, 0.5) && s.layer[1].repeat_x == 0 && s.layer[1].repeat_y == 0
          && s.layer[1].alpha == 128,
       "the near layer");
    /* The Muralla set that painted black: alpha=1 is fully opaque, repeat_x
     * accepts 0 and 1, and an unknown name= key does not drop the layer. */
    const char *muralla =
        "[layer]\n"
        "name=sky\n"
        "file=sky.png\n"
        "factor=0\n"
        "factor_y=0\n"
        "y=0\n"
        "repeat_x=0\n"
        "autoscroll=0\n"
        "alpha=1\n"
        "[layer]\n"
        "name=clouds\n"
        "file=clouds.png\n"
        "factor=0.03\n"
        "factor_y=0\n"
        "y=0\n"
        "repeat_x=1\n"
        "autoscroll=10\n"
        "alpha=1\n"
        "[layer]\n"
        "name=far_peaks\n"
        "file=far_peaks.png\n"
        "factor=0.06\n"
        "y=12\n"
        "repeat_x=1\n"
        "alpha=1\n"
        "[layer]\n"
        "name=mid_range\n"
        "file=mid_range.png\n"
        "factor=0.15\n"
        "y=92\n"
        "repeat_x=1\n"
        "alpha=1\n"
        "[layer]\n"
        "name=foothills\n"
        "file=foothills.png\n"
        "factor=0.3\n"
        "y=232\n"
        "repeat_x=1\n"
        "alpha=1\n"
        "[layer]\n"
        "name=treeline\n"
        "file=treeline.png\n"
        "factor=0.55\n"
        "y=316\n"
        "repeat_x=1\n"
        "alpha=1\n";
    ck(parallax_parse(&s, muralla) == 6, "the Muralla ini keeps all six layers (got %d)", s.n);
    ck(s.layer[0].alpha == 255 && s.layer[1].alpha == 255 && s.layer[5].alpha == 255,
       "alpha=1 is fully opaque, not 1/255 (got %d)", s.layer[0].alpha);
    ck(s.layer[0].repeat_x == 0 && s.layer[1].repeat_x == 1, "repeat_x accepts 0 and 1");
    ck(!strcmp(s.layer[0].file, "sky.png") && !strcmp(s.layer[5].file, "treeline.png"),
       "name= is ignored and the files stay");
    ck(s.layer[0].y == 0 && s.layer[2].y == 12 && s.layer[3].y == 92
          && s.layer[4].y == 232 && s.layer[5].y == 316, "the layer y offsets");
    ck(near(s.layer[1].factor, 0.03) && near(s.layer[1].autoscroll, 10)
          && near(s.layer[4].factor, 0.3) && near(s.layer[5].factor, 0.55),
       "the Muralla factors");
    ck(parallax_parse(&s, "[layer]\nfile=a.png\nalpha=1.0\n") == 1 && s.layer[0].alpha == 255,
       "alpha=1.0 is fully opaque");
    ck(parallax_parse(&s, "[layer]\nfile=a.png\nalpha=0\n") == 1 && s.layer[0].alpha == 0,
       "alpha=0 stays transparent");
    ck(parallax_parse(&s, "[layer]\nfile=a.png\nalpha=2\n") == 1 && s.layer[0].alpha == 2,
       "an integer above 1 is still a byte");
    ck(parallax_parse(&s, "[layer]\nfile=a.png\nrepeat_x=off\n") == 1 && s.layer[0].repeat_x == 0,
       "repeat_x=off still means do not tile");
    ck(parallax_parse(&s, "[layer]\nname=cave\nfile=a.png\nrepeat_y=off\n") == 1
          && s.layer[0].repeat_y == 0 && !strcmp(s.layer[0].file, "a.png"),
       "name= is accepted and repeat_y=off does not tile");
    ck(parallax_parse(&s, "# nothing\n") < 0, "a file with no layer is refused");
    Config c;
    config_init(&c);
    ck(c.parallax < 0, "parallax starts unset, which means on when a set exists");
    ck(config_set(&c, "parallax", "off") == 1 && c.parallax == 0, "parallax=off");
    ck(config_set(&c, "parallax", "on") == 1 && c.parallax == 1, "parallax=on");
    ck(config_set(&c, "parallax", "maybe") == 0 && c.parallax == 1, "a bad value is refused");
    ck(c.parallax_sky < 0, "parallax_sky starts unset, which means on");
    ck(config_set(&c, "parallax_sky", "off") == 1 && c.parallax_sky == 0, "parallax_sky=off");
    ck(config_set(&c, "parallax_sky", "on") == 1 && c.parallax_sky == 1, "parallax_sky=on");
    ck(config_set(&c, "parallax_sky", "maybe") == 0 && c.parallax_sky == 1, "a bad parallax_sky is refused");
    char buf[512];
    config_render(&c, buf, sizeof buf);
    Config d;
    config_init(&d);
    config_parse(&d, buf);
    ck(d.parallax == 1 && d.parallax_sky == 1, "parallax and parallax_sky round-trip");
    parallax_set_free(&s);
}

static void t_math(void)
{
    printf("scroll          ");
    ck(near(parallax_png_x(0, 80, 0, 0, 0, 4, 4), 0), "factor 0 ignores the camera");
    ck(near(parallax_png_x(0, 80, 1, 0, 0, 4, 4), 320), "factor 1 moves with the ground, in output pixels");
    ck(near(parallax_png_x(0, 80, 0.5, 0, 0, 4, 4), 160), "factor 0.5 is the old far-strip rate");
    ck(near(parallax_png_x(10, 0, 1, 12, 0.5, 4, 4), 16), "autoscroll adds output pixels per second");
    ck(near(parallax_png_x(0, 80, 1, 0, 0, 2, 4), 320), "a 4x painting on a 2x frame still tracks the world");
    ck(parallax_wrap(5, 4) == 1, "repeat wraps past the image");
    ck(parallax_wrap(-1, 4) == 3, "repeat wraps a negative offset");
    ck(parallax_wrap(0, 4) == 0, "zero stays");
    ck(near(parallax_camera(1, 1, 0, 80, 0.5), 40), "the same scene lerps the camera");
    ck(near(parallax_camera(1, 2, 0, 10, 0.5), 10), "a scene change snaps to the new camera");
    ck(near(parallax_camera(3, 3, 100, 100, 0), 100), "alpha 0 on one scene is the previous camera");
}

static void t_suppress(void)
{
    printf("suppress        ");
    ck(!parallax_suppress(1, 0), "no layers: the original backdrop stays");
    ck(!parallax_suppress(0, 3), "parallax=off keeps the original backdrop");
    ck(parallax_suppress(1, 2), "layers plus on hides the panorama and the far strip");
    ck(!parallax_hides_backdrop(), "nothing is armed, so town_render draws the original");
}

static void t_paint(void)
{
    printf("paint           ");
    parallax_reset();
    parallax_set_enabled(1);
    ParallaxSet s;
    memset(&s, 0, sizeof s);
    ck(parallax_parse(&s, "[layer]\nfile=sky.png\nfactor=1\nrepeat_x=on\nscale=1\n") == 1, "one layer");
    uint8_t rgba[4 * 4 * 4];
    for (int i = 0; i < 16; i++) {
        rgba[i * 4] = (uint8_t)(i * 10);
        rgba[i * 4 + 1] = 0;
        rgba[i * 4 + 2] = 0;
        rgba[i * 4 + 3] = 255;
    }
    ck(parallax_layer_rgba(&s, 0, rgba, 4, 4), "pixels attached");
    /* The library paints from a scanned set.  Park this one as a town default
     * by scanning a directory the test writes. */
    parallax_set_free(&s);
    const char *root = "/tmp/zel_parallax_test";
    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/parallax/town/muralla", root, root);
    ck(system(cmd) == 0, "temp art folders");
    FILE *f = fopen("/tmp/zel_parallax_test/parallax/town/muralla/layers.ini", "w");
    ck(f != NULL, "layers.ini");
    if (f) {
        fputs("[layer]\nfile=sky.png\nfactor=0\nscale=1\nrepeat_x=on\nalpha=255\n", f);
        fclose(f);
    }
    uint8_t pix[2 * 2 * 3] = { 255, 0, 0,  255, 0, 0,  255, 0, 0,  255, 0, 0 };
    ck(png_write_rgb("/tmp/zel_parallax_test/parallax/town/muralla/sky.png", pix, 2, 2) == 0, "synthetic png");
    int n = parallax_scan(root);
    ck(n == 1, "the town set loads (got %d)", n);
    const ParallaxSet *town = parallax_for_town(1);
    ck(town && town->n == 1 && town->layer[0].w == 2 && town->layer[0].h == 2
          && !strcmp(town->layer[0].file, "sky.png"),
       "Muralla is found by index, header only");
    ck(parallax_for_town(2) == NULL, "Satono has no set and no default");
    ck(parallax_for_cave("MP10") == NULL, "a cave with no folder has no set");
    /* default fallback */
    snprintf(cmd, sizeof cmd, "rm -rf %s/parallax/cave && mkdir -p %s/parallax/town/default", root, root);
    system(cmd);
    f = fopen("/tmp/zel_parallax_test/parallax/town/default/layers.ini", "w");
    if (f) { fputs("[layer]\nfile=sky.png\nfactor=0.25\nscale=1\n", f); fclose(f); }
    snprintf(cmd, sizeof cmd, "cp %s/parallax/town/muralla/sky.png %s/parallax/town/default/sky.png", root, root);
    system(cmd);
    parallax_reset();
    parallax_set_enabled(1);
    /* re-scan both; muralla still wins over default for index 1 */
    f = fopen("/tmp/zel_parallax_test/parallax/town/muralla/layers.ini", "w");
    if (f) { fputs("[layer]\nfile=sky.png\nfactor=0\nscale=1\n", f); fclose(f); }
    ck(parallax_scan(root) == 2, "muralla and default both load");
    ck(parallax_for_town(1) && near(parallax_for_town(1)->layer[0].factor, 0), "Muralla beats default");
    ck(parallax_for_town(3) && near(parallax_for_town(3)->layer[0].factor, 0.25), "Bosque falls through to default");
    parallax_set_enabled(0);
    ck(parallax_for_town(1) == NULL, "parallax=off hides every set");
    parallax_set_enabled(1);

    /* Punch the layer through holes and leave a tile pixel alone. */
    uint8_t idx[8 * 4];
    memset(idx, 0, sizeof idx);
    idx[1] = 0x40;                              /* a tile, not a hole */
    uint8_t rgb[8 * 4 * 3];
    memset(rgb, 7, sizeof rgb);
    parallax_arm(idx, 8, 4, PARALLAX_TOWN, 1, 0, 0, 0, 0, 0, 8, 4);
    ck(parallax_hides_backdrop(), "an armed Muralla set suppresses the original backdrop");
    const uint8_t *out = parallax_composite(rgb, 8, 4);
    ck(out && out[0] == 255 && out[1] == 0, "a hole becomes the layer");
    ck(out && out[3] == 7, "a tile pixel is left as the playfield drew it (got %d)", out ? out[3] : -1);
    parallax_arm(NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    ck(!parallax_hides_backdrop(), "disarming brings the original backdrop back");
    parallax_reset();
}

/* The Muralla set that shipped: exact sizes, alpha=1, repeat_x 0/1, name=.
 * Drawn through parallax_composite the way the game presents a frame. */
static int write_solid(const char *path, int w, int h, uint8_t r, uint8_t g, uint8_t b)
{
    size_t n = (size_t)w * (size_t)h;
    uint8_t *px = (uint8_t *)malloc(n * 3);
    if (!px) return -1;
    for (size_t i = 0; i < n; i++) {
        px[i * 3] = r;
        px[i * 3 + 1] = g;
        px[i * 3 + 2] = b;
    }
    int rc = png_write_rgb(path, px, w, h);
    free(px);
    return rc;
}

static int grab_begin(const char *path, int *saved)
{
    fflush(stderr);
    *saved = dup(STDERR_FILENO);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || *saved < 0) return 0;
    dup2(fd, STDERR_FILENO);
    close(fd);
    return 1;
}

static void grab_end(int saved)
{
    fflush(stderr);
    if (saved >= 0) {
        dup2(saved, STDERR_FILENO);
        close(saved);
    }
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    char *b = (char *)malloc((size_t)n + 1);
    if (!b) { fclose(f); return NULL; }
    size_t got = fread(b, 1, (size_t)n, f);
    b[got] = 0;
    fclose(f);
    return b;
}

static const char *MURALLA_INI =
    "[layer]\n"
    "name=sky\n"
    "file=sky.png\n"
    "factor=0\n"
    "factor_y=0\n"
    "y=0\n"
    "repeat_x=0\n"
    "autoscroll=0\n"
    "alpha=1\n"
    "[layer]\n"
    "name=clouds\n"
    "file=clouds.png\n"
    "factor=0.03\n"
    "factor_y=0\n"
    "y=0\n"
    "repeat_x=1\n"
    "autoscroll=10\n"
    "alpha=1\n"
    "[layer]\n"
    "name=far_peaks\n"
    "file=far_peaks.png\n"
    "factor=0.06\n"
    "y=12\n"
    "repeat_x=1\n"
    "alpha=1\n"
    "[layer]\n"
    "name=mid_range\n"
    "file=mid_range.png\n"
    "factor=0.15\n"
    "y=92\n"
    "repeat_x=1\n"
    "alpha=1\n"
    "[layer]\n"
    "name=foothills\n"
    "file=foothills.png\n"
    "factor=0.3\n"
    "y=232\n"
    "repeat_x=1\n"
    "alpha=1\n"
    "[layer]\n"
    "name=treeline\n"
    "file=treeline.png\n"
    "factor=0.55\n"
    "y=316\n"
    "repeat_x=1\n"
    "alpha=1\n";

static void t_muralla(void)
{
    printf("muralla         ");
    gfx_pal_init();
    ck(PAL_RGB[5][0] == 0 && PAL_RGB[5][1] == 0 && PAL_RGB[5][2] == 125, "palette index 5 is navy (0,0,125)");
    ck(PAL_RGB[0x28][0] == 0 && PAL_RGB[0x28][1] == 0 && PAL_RGB[0x28][2] == 125, "palette index 0x28 is the same navy");
    parallax_set_sky(1);
    ck(parallax_sky_on() && parallax_town_rows() == PARALLAX_TOWN_TILE_H, "sky holes are on, so the window covers the tiles");
    ck(PARALLAX_SRC_Y + PARALLAX_TOWN_TILE_H == 142, "the tile window stops where the near strips start");
    ck(PARALLAX_TOWN_TILE_H * 4 == 512 && PARALLAX_VIEW_W * 4 == 896, "4x tile window is 896x512");
    ck(parallax_punch_sky(0x40 | 5) && parallax_punch_sky(0x40 | 0x28), "a town tile painted navy is a hole");
    ck(!parallax_punch_sky(0x2C) && !parallax_punch_sky(0x41), "the flat sky index and a red tile stay");
    parallax_set_sky(0);
    ck(!parallax_punch_sky(0x45) && parallax_town_rows() == PARALLAX_TOWN_H, "parallax_sky=off keeps navy and the 88-row window");
    parallax_set_sky(1);

    const char *root = "/tmp/zel_parallax_muralla";
    char cmd[512];
    snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/parallax/town/muralla", root, root);
    ck(system(cmd) == 0, "muralla art folder");
    FILE *f = fopen("/tmp/zel_parallax_muralla/parallax/town/muralla/layers.ini", "w");
    ck(f != NULL, "muralla layers.ini");
    if (f) { fputs(MURALLA_INI, f); fclose(f); }
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/sky.png", 896, 512, 255, 0, 0) == 0, "sky 896x512");
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/clouds.png", 1800, 168, 0, 255, 0) == 0, "clouds 1800x168");
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/far_peaks.png", 1280, 380, 0, 0, 255) == 0, "far peaks 1280x380");
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/mid_range.png", 1160, 420, 255, 255, 0) == 0, "mid range 1160x420");
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/foothills.png", 1120, 280, 255, 0, 255) == 0, "foothills 1120x280");
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/treeline.png", 1520, 196, 0, 255, 255) == 0, "treeline 1520x196");

    parallax_reset();
    parallax_set_enabled(1);
    parallax_set_sky(1);
    int saved = -1;
    ck(grab_begin("/tmp/zel_parallax_muralla.log", &saved), "capture the startup log");
    int nsets = parallax_scan(root);
    grab_end(saved);
    ck(nsets == 1, "the muralla set is found (got %d)", nsets);
    char *log = slurp("/tmp/zel_parallax_muralla.log");
    ck(log && strstr(log, "[parallax] town muralla: 6 layers"), "startup log names the six layers (got %s)", log ? log : "none");
    ck(log && !strstr(log, "unknown key 'name'"), "name= is accepted silently (got %s)", log ? log : "none");
    free(log);
    const ParallaxSet *town = parallax_for_town(1);
    ck(town && town->n == 6 && town->layer[0].w == 896 && town->layer[0].h == 512
          && town->layer[0].alpha == 255 && town->layer[1].w == 1800 && town->layer[5].h == 196,
       "headers match the sheets and alpha=1 decoded as opaque");

    /* 320x200 indexed frame, presented at 4x, the way an HD pack does. */
    enum { SW = 320, SH = 200, SCALE = 4, DW = SW * SCALE, DH = SH * SCALE };
    static uint8_t idx[SW * SH];
    static uint8_t big[DW * DH * 3];
    memset(idx, 0, sizeof idx);
    memset(big, 0, sizeof big);
    /* A navy pixel the tile blit did not turn into a hole (a sprite on top). */
    int below = 110;
    idx[below * SW + PARALLAX_SRC_X + 1] = 0x40 | 5;
    for (int oy = below * SCALE; oy < below * SCALE + SCALE; oy++)
        for (int ox = (PARALLAX_SRC_X + 1) * SCALE; ox < (PARALLAX_SRC_X + 1) * SCALE + SCALE; ox++)
            big[((size_t)oy * DW + ox) * 3 + 2] = 125;
    idx[20 * SW + PARALLAX_SRC_X] = 0x41;
    for (int oy = 20 * SCALE; oy < 20 * SCALE + SCALE; oy++)
        for (int ox = PARALLAX_SRC_X * SCALE; ox < PARALLAX_SRC_X * SCALE + SCALE; ox++)
            big[((size_t)oy * DW + ox) * 3] = 9;
    int rows = parallax_town_rows();
    parallax_arm(idx, SW, SH, PARALLAX_TOWN, 1, 0, 0, 0, PARALLAX_SRC_X, PARALLAX_SRC_Y, PARALLAX_VIEW_W, rows);
    ck(parallax_hides_backdrop(), "Muralla suppresses the original panorama");
    const uint8_t *out = parallax_composite(big, DW, DH);
    int top = ((PARALLAX_SRC_Y * SCALE) * (SW * SCALE) + PARALLAX_SRC_X * SCALE) * 3;
    ck(out && out[top] == 0 && out[top + 1] == 255 && out[top + 2] == 0,
       "the top of the backdrop is the opaque cloud sheet, not black (got %d,%d,%d)",
       out ? out[top] : -1, out ? out[top + 1] : -1, out ? out[top + 2] : -1);
    /* local y 400 is source y 114, inside the tile rows, where the treeline sits. */
    int low_y = (PARALLAX_SRC_Y + 100) * SCALE;
    int low = (low_y * (SW * SCALE) + PARALLAX_SRC_X * SCALE) * 3;
    ck(out && out[low] == 0 && out[low + 1] == 255 && out[low + 2] == 255,
       "between the buildings the treeline shows (got %d,%d,%d)",
       out ? out[low] : -1, out ? out[low + 1] : -1, out ? out[low + 2] : -1);
    int navy = (below * SCALE) * (SW * SCALE) + (PARALLAX_SRC_X + 1) * SCALE;
    ck(out && out[navy * 3] == 0 && out[navy * 3 + 1] == 0 && out[navy * 3 + 2] == 125,
       "a navy pixel left in the frame (a sprite) is not punched");
    int tile = (20 * SCALE) * (SW * SCALE) + PARALLAX_SRC_X * SCALE;
    ck(out && out[tile * 3] == 9, "a solid tile pixel stays");

    /* repeat_x=0: one pixel past the 896-wide sky, with no later layer covering
     * it, would be skipped.  Clouds repeat, so the top stays covered.  A
     * one-layer set proves the sky does not wrap. */
    parallax_reset();
    parallax_set_enabled(1);
    snprintf(cmd, sizeof cmd, "rm -rf %s/parallax && mkdir -p %s/parallax/town/muralla", root, root);
    if (system(cmd) != 0) ck(0, "narrow-sky folders");
    f = fopen("/tmp/zel_parallax_muralla/parallax/town/muralla/layers.ini", "w");
    if (f) {
        fputs("[layer]\nname=sky\nfile=sky.png\nfactor=0\nscale=4\nrepeat_x=0\nalpha=1\ny=0\n", f);
        fclose(f);
    }
    ck(write_solid("/tmp/zel_parallax_muralla/parallax/town/muralla/sky.png", 4, 4, 255, 0, 0) == 0, "a narrow sky");
    ck(parallax_scan(root) == 1, "the narrow sky loads");
    memset(idx, 0, sizeof idx);
    memset(big, 0, sizeof big);
    parallax_arm(idx, SW, SH, PARALLAX_TOWN, 1, 0, 0, 0, PARALLAX_SRC_X, PARALLAX_SRC_Y, PARALLAX_VIEW_W, PARALLAX_TOWN_H);
    out = parallax_composite(big, DW, DH);
    ck(out && out[top] == 255, "repeat_x=0 still draws the pixels that exist");
    int past = ((PARALLAX_SRC_Y * SCALE) * (SW * SCALE) + (PARALLAX_SRC_X * SCALE + 8)) * 3;
    ck(out && out[past] == 0, "repeat_x=0 does not wrap (got %d)", out ? out[past] : -1);

    /* A missing sheet is warned and dropped; the set that remains still loads.
     * A Windows backslash in file= is a normal path separator. */
    parallax_reset();
    parallax_set_enabled(1);
    snprintf(cmd, sizeof cmd, "rm -rf %s/parallax && mkdir -p %s/parallax/town/muralla/sub", root, root);
    if (system(cmd) != 0) ck(0, "backslash-path folders");
    f = fopen("/tmp/zel_parallax_muralla/parallax/town/muralla/layers.ini", "w");
    if (f) {
        fputs("[layer]\nfile=missing.png\nalpha=1\n[layer]\nfile=sub\\sky.png\nalpha=1\nscale=1\n", f);
        fclose(f);
    }
    uint8_t pix[2 * 2 * 3] = { 0, 0, 255, 0, 0, 255, 0, 0, 255, 0, 0, 255 };
    ck(png_write_rgb("/tmp/zel_parallax_muralla/parallax/town/muralla/sub/sky.png", pix, 2, 2) == 0, "backslash target");
    saved = -1;
    grab_begin("/tmp/zel_parallax_muralla.log", &saved);
    nsets = parallax_scan(root);
    grab_end(saved);
    log = slurp("/tmp/zel_parallax_muralla.log");
    ck(nsets == 1 && parallax_for_town(1) && parallax_for_town(1)->n == 1, "the missing sheet is dropped, the other stays");
    ck(log && strstr(log, "[parallax] town muralla: cannot load missing.png"), "a failed sheet is warned (got %s)", log ? log : "none");
    ck(log && strstr(log, "[parallax] town muralla: 1 layer"), "the count is the sheets that loaded");
    free(log);
    memset(idx, 0x40, sizeof idx);
    idx[PARALLAX_SRC_Y * SW + PARALLAX_SRC_X] = 0;
    static uint8_t small[SW * SH * 3];
    memset(small, 3, sizeof small);
    parallax_arm(idx, SW, SH, PARALLAX_TOWN, 1, 0, 0, 0, PARALLAX_SRC_X, PARALLAX_SRC_Y, 8, 4);
    out = parallax_composite(small, SW, SH);
    ck(out && out[(PARALLAX_SRC_Y * SW + PARALLAX_SRC_X) * 3 + 2] == 255, "a backslash in file= still decodes");
    parallax_reset();
    parallax_set_sky(1);
}

static uint32_t mix(uint32_t h, uint32_t v) { h ^= v; return h * 16777619u; }

static uint32_t physics_hash(void)
{
    static Map map;
    static Tileset tiles;
    static char rows[MAP_ROWS][MAP_MAX_WIDTH + 1];
    static const char *ptr[MAP_ROWS];
    memset(&tiles, 0, sizeof tiles);
    static const uint8_t pass[24] = {0, 1, 2, 8, 0x0B, 0x0C};
    memcpy(tiles.lists, pass, 24);
    for (int r = 0; r < MAP_ROWS; r++) {
        memset(rows[r], r >= 13 ? '6' : '.', 64);
        rows[r][64] = 0;
        ptr[r] = rows[r];
    }
    map_from_text(&map, 64, ptr);
    static Game g;
    game_init(&g, &map, &tiles);
    g.present = NULL;
    game_place(&g, 20, 10, 0);
    game_first_frame(&g);
    uint32_t h = 2166136261u;
    for (int i = 0; i < 30; i++) {
        g.dirs = (i % 3) ? DIR_RIGHT : DIR_UP;
        game_step(&g);
        h = mix(h, g.frame_no);
        h = mix(h, (uint32_t)game_hero_map_col(&g));
        h = mix(h, (uint32_t)game_hero_map_row(&g));
        h = mix(h, g.rng);
        h = mix(h, g.rng_calls);
    }
    return h;
}

static void t_underground(void)
{
    printf("underground     ");
    const char *root = "/tmp/zel_parallax_ug";
    char cmd[512];
    snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/parallax/town/satono", root, root);
    ck(system(cmd) == 0, "satono art folder");
    FILE *f = fopen("/tmp/zel_parallax_ug/parallax/town/satono/layers.ini", "w");
    if (f) { fputs("[layer]\nfile=sky.png\nfactor=0\nscale=1\nrepeat_x=on\nalpha=255\n", f); fclose(f); }
    uint8_t pix[4 * 3];
    pix[0] = 255; pix[1] = 0; pix[2] = 0;
    pix[3] = 255; pix[4] = 0; pix[5] = 0;
    pix[6] = 255; pix[7] = 0; pix[8] = 0;
    pix[9] = 255; pix[10] = 0; pix[11] = 0;
    ck(png_write_rgb("/tmp/zel_parallax_ug/parallax/town/satono/sky.png", pix, 2, 2) == 0, "satono png");
    parallax_reset();
    parallax_set_enabled(1);
    parallax_set_sky(1);
    ck(parallax_scan(root) == 1 && parallax_for_town(2), "index 2 finds satono");

    static TownMap map;
    static TownTiles tiles;
    static Town town;
    memset(&map, 0, sizeof map);
    memset(&tiles, 0, sizeof tiles);
    memset(&town, 0, sizeof town);
    map.width = 40;
    map.index = 2;
    map.town_flags = 1;
    memset(town.scr_copy, 0xFE, sizeof town.scr_copy);
    for (int r = 0; r < 8; r++)
        for (int k = 0; k < 8; k++) {
            tiles.cell[1].px[r][k] = (uint8_t)(FB_GT | 0);   /* palette black: the open cave */
            tiles.cell[2].px[r][k] = (uint8_t)(FB_GT | 0);
        }
    tiles.cell[2].px[3][3] = (uint8_t)(FB_GT | 1);           /* one lit pixel: a wall */
    tiles.present[1] = tiles.present[2] = 1;
    map.grid[4][3] = 1;     /* screen (0, 3) is y 102 */
    map.grid[5][3] = 2;     /* the wall beside it */
    map.grid[6][2] = 1;     /* the same black cell above y 102 */
    town.map = &map;
    town.tiles = &tiles;
    town.hero_scr_col = -1;
    town.scroll_col = 0;

    static uint8_t fb[FB_W * FB_H];
    parallax_arm(fb, FB_W, FB_H, PARALLAX_TOWN, 2, 0, 0, 0,
                 PARALLAX_SRC_X, PARALLAX_SRC_Y, PARALLAX_VIEW_W, parallax_town_rows());
    ck(parallax_hides_backdrop(), "satono's set is armed");
    town_render(fb, &town);
    ck(fb[102 * FB_W + 48] == 0 && fb[(102 + 7) * FB_W + 48 + 7] == 0,
       "an all-black cell at y 102 is a hole");
    ck(fb[(102 + 3) * FB_W + 56 + 3] == (uint8_t)(FB_GT | 1), "the wall's lit pixel stays");
    ck(fb[102 * FB_W + 56] == (uint8_t)(FB_GT | 0) && fb[(102 + 7) * FB_W + 56 + 7] == (uint8_t)(FB_GT | 0),
       "black pixels in a wall are not holes");
    ck(fb[94 * FB_W + 64] == (uint8_t)(FB_GT | 0), "the same black cell above y 102 stays black");

    map.town_flags = 0;
    town_render(fb, &town);
    ck(fb[102 * FB_W + 48] == 0, "Satono's index keeps the opening open when the flag byte is clear");

    map.town_flags = 1;
    parallax_arm(NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    town_render(fb, &town);
    ck(fb[102 * FB_W + 48] == (uint8_t)(FB_GT | 0), "without a set the open cave stays the original black");
    parallax_reset();
}

static void t_cave_holes(void)
{
    printf("cave holes      ");
    const char *root = "/tmp/zel_parallax_cave";
    char cmd[640];
    snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/parallax/cave/mp20 %s/parallax/cave/mp21", root, root, root);
    ck(system(cmd) == 0, "cave art folders");
    FILE *f = fopen("/tmp/zel_parallax_cave/parallax/cave/mp20/layers.ini", "w");
    if (f) {
        fputs("[layer]\nname=far\nfile=far.png\nfactor=0.25\nfactor_y=1\nrepeat_y=on\nscale=1\nalpha=255\n", f);
        fclose(f);
    }
    f = fopen("/tmp/zel_parallax_cave/parallax/cave/mp21/layers.ini", "w");
    if (f) { fputs("[layer]\nfile=near.png\nfactor=0.9\nscale=1\nalpha=255\n", f); fclose(f); }
    uint8_t red[2 * 2 * 3];
    for (int i = 0; i < 4; i++) { red[i * 3] = 255; red[i * 3 + 1] = 0; red[i * 3 + 2] = 0; }
    uint8_t col[1 * 2 * 3] = { 255, 0, 0,  0, 255, 0 };
    ck(png_write_rgb("/tmp/zel_parallax_cave/parallax/cave/mp20/far.png", col, 1, 2) == 0, "mp20 png");
    ck(png_write_rgb("/tmp/zel_parallax_cave/parallax/cave/mp21/near.png", red, 2, 2) == 0, "mp21 png");
    parallax_reset();
    parallax_set_enabled(1);
    int saved = -1;
    ck(grab_begin("/tmp/zel_parallax_cave.log", &saved), "capture cave load log");
    int n = parallax_scan(root);
    grab_end(saved);
    char *log = slurp("/tmp/zel_parallax_cave.log");
    ck(n == 2, "mp20 and mp21 both load (got %d)", n);
    ck(log && !strstr(log, "unknown key"), "name= on a cave layer is silent (got %s)", log ? log : "none");
    free(log);
    const ParallaxSet *mp20 = parallax_for_cave("MP20");
    const ParallaxSet *mp21 = parallax_for_cave("MP21");
    ck(mp21 && mp21 != mp20 && near(mp21->layer[0].factor, 0.9), "an exact MP21 folder wins");
    ck(mp20 && mp20->layer[0].repeat_y == 1 && near(mp20->layer[0].factor_y, 1), "repeat_y and factor_y loaded");

    snprintf(cmd, sizeof cmd, "rm -rf %s/parallax/cave/mp21", root);
    ck(system(cmd) == 0, "drop the exact MP21 folder");
    parallax_reset();
    parallax_set_enabled(1);
    ck(parallax_scan(root) == 1, "only mp20 remains");
    ck(parallax_for_cave("MP21") == parallax_for_cave("MP20") && parallax_for_cave("MP21"),
       "MP21 falls back to the cavern's MP20");
    ck(parallax_for_cave("mp2d") == parallax_for_cave("MP20"), "MP2D falls back to MP20");
    ck(parallax_for_cave("MP10") == NULL, "another cavern does not borrow MP20");

    enum { W = 24, H = 8 };
    uint8_t idx[W * H];
    memset(idx, 5, sizeof idx);
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) idx[y * W + x] = 0;
    idx[0 * W + 8] = 0; idx[0 * W + 9] = 0; idx[0 * W + 10] = 0;
    idx[4 * W + 9] = 0;
    for (int y = 0; y < 8; y++)
        for (int x = 16; x < 24; x++) idx[y * W + x] = 0;
    uint8_t mask[PARALLAX_CAVE_ROWS * PARALLAX_CAVE_COLS];
    memset(mask, 0, sizeof mask);
    mask[0] = 1;
    uint8_t rgb[W * H * 3];
    memset(rgb, 9, sizeof rgb);
    parallax_arm_cave(idx, W, H, "MP21", 0, 0, 0, 0, 0, W, H, mask, 0, 0);
    const uint8_t *out = parallax_composite(rgb, W, H);
    ck(out && out[0] == 255 && out[1] == 0, "an empty cell shows the layer");
    ck(out && out[8 * 3] == 255 && out[10 * 3] == 255, "black pixels connected to the empty cell are holes");
    ck(out && out[11 * 3] == 9, "a coloured rock pixel stays");
    ck(out && out[(4 * W + 9) * 3] == 9, "isolated black dither inside the rock stays");
    ck(out && out[16 * 3] == 9, "a black tile that does not touch an empty cell stays");
    parallax_arm_cave(idx, W, H, "MP21", 0, 0, 0, 0, 0, W, H, NULL, 0, 0);
    out = parallax_composite(rgb, W, H);
    ck(out && out[(4 * W + 9) * 3] == 255, "without the mask every black pixel is a hole");

    memset(idx, 0, sizeof idx);
    memset(rgb, 3, sizeof rgb);
    parallax_arm_cave(idx, W, H, "MP20", 0, 2, 0, 0, 0, W, H, NULL, 0, 0);
    out = parallax_composite(rgb, W, H);
    ck(out && out[0] == 255 && out[1] == 0 && out[2] == 0,
       "repeat_y wraps cam_y onto the sheet (got %d,%d,%d)",
       out ? out[0] : -1, out ? out[1] : -1, out ? out[2] : -1);
    parallax_arm_cave(idx, W, H, "MP20", 0, 0, 0, 0, 0, W, H, NULL, 0, 0);
    out = parallax_composite(rgb, W, H);
    ck(out && out[0] == 255 && out[W * 3 + 1] == 255, "the two rows of the sheet are red then green");

    parallax_reset();
    parallax_set_enabled(1);
    snprintf(cmd, sizeof cmd, "rm -rf %s/parallax && mkdir -p %s/parallax/cave/mp10", root, root);
    ck(system(cmd) == 0, "mp10 folder");
    f = fopen("/tmp/zel_parallax_cave/parallax/cave/mp10/layers.ini", "w");
    if (f) { fputs("[layer]\nfile=far.png\nfactor_y=1\nrepeat_y=off\nscale=1\nalpha=255\n", f); fclose(f); }
    ck(png_write_rgb("/tmp/zel_parallax_cave/parallax/cave/mp10/far.png", col, 1, 2) == 0, "mp10 png");
    ck(parallax_scan(root) == 1, "mp10 loads");
    memset(rgb, 3, sizeof rgb);
    parallax_arm_cave(idx, W, H, "MP10", 0, 2, 0, 0, 0, W, H, NULL, 0, 0);
    out = parallax_composite(rgb, W, H);
    ck(out && out[0] == 3, "repeat_y=off does not wrap (got %d)", out ? out[0] : -1);

    int acc = 0, prev = 0, have = 0;
    ck(parallax_unwrap(&acc, &prev, &have, 63, 64) == 63, "row 63 starts there");
    ck(parallax_unwrap(&acc, &prev, &have, 0, 64) == 64, "the cave row wrap steps forward");
    ck(parallax_unwrap(&acc, &prev, &have, 0, 64) == 64, "holding the row does not move");
    have = 0;
    ck(parallax_unwrap(&acc, &prev, &have, 95, 96) == 95, "MP21's last column");
    ck(parallax_unwrap(&acc, &prev, &have, 0, 96) == 96, "MP21's column wrap steps forward");
    have = 0;
    ck(parallax_unwrap(&acc, &prev, &have, 0, 64) == 0, "row 0 starts there");
    ck(parallax_unwrap(&acc, &prev, &have, 63, 64) == -1, "row 0 to 63 steps backward across the seam");
    parallax_reset();
}

/* The release present order: MCGA, then HD replacements, then parallax.
 * Satono's open cave below y 102 is sky-masked pixels drawn as palette black
 * (0x40), often inside a tile that also holds a wall, and an HD PNG then
 * covers the indexed colour.  A generated pack stands in for the art. */
static void save_zoom(const char *path, const uint8_t *rgb, int w, int h,
                      int x0, int y0, int cw, int ch, int zoom)
{
    int ow = cw * zoom, oh = ch * zoom;
    uint8_t *o = (uint8_t *)malloc((size_t)ow * oh * 3);
    if (!o) return;
    for (int y = 0; y < oh; y++)
        for (int x = 0; x < ow; x++) {
            int sx = x0 + x / zoom, sy = y0 + y / zoom;
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            memcpy(o + ((size_t)y * ow + x) * 3, rgb + ((size_t)sy * w + sx) * 3, 3);
        }
    png_write_rgb(path, o, ow, oh);
    free(o);
}

static const uint8_t *present_hd(uint8_t *fb, int *ow, int *oh)
{
    static uint8_t rgb[FB_W * FB_H * 3];
    hd_bind_indexed(fb, FB_W, FB_H);
    video_mcga_to_rgb(fb, rgb);
    const uint8_t *pic = hd_composite(rgb, FB_W, FB_H, ow, oh);
    if (!pic) { *ow = FB_W; *oh = FB_H; pic = rgb; }
    return parallax_composite(pic, *ow, *oh);
}

static void t_satono_street(void)
{
    printf("satono street   ");
    const char *root = "/tmp/zel_satono_street";
    char cmd[768];
    snprintf(cmd, sizeof cmd,
             "rm -rf %s && mkdir -p %s/parallax/town/satono %s/parallax/town/muralla %s/town/tiles/2",
             root, root, root, root);
    ck(system(cmd) == 0, "satono street folders");
    FILE *f = fopen("/tmp/zel_satono_street/parallax/town/satono/layers.ini", "w");
    if (f) {
        fputs("[layer]\nfile=cave.png\nfactor=0\nscale=2\nrepeat_x=on\nrepeat_y=on\nalpha=255\n", f);
        fclose(f);
    }
    f = fopen("/tmp/zel_satono_street/parallax/town/muralla/layers.ini", "w");
    if (f) {
        fputs("[layer]\nfile=cave.png\nfactor=0\nscale=2\nrepeat_x=on\nrepeat_y=on\nalpha=255\n", f);
        fclose(f);
    }
    uint8_t cyan[8 * 8 * 3];
    for (int i = 0; i < 64; i++) { cyan[i * 3] = 0; cyan[i * 3 + 1] = 190; cyan[i * 3 + 2] = 210; }
    ck(png_write_rgb("/tmp/zel_satono_street/parallax/town/satono/cave.png", cyan, 8, 8) == 0, "cave layer");
    ck(png_write_rgb("/tmp/zel_satono_street/parallax/town/muralla/cave.png", cyan, 8, 8) == 0, "muralla layer");
    /* Pillar: the open half is transparent in the HD redo, the post is pink.
     * Wall and cobbles are opaque, the way a tile pack replaces them. */
    uint8_t pillar[16 * 16 * 4], wall[16 * 16 * 4], cobble[16 * 16 * 4];
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            int i = (y * 16 + x) * 4;
            int open = x < 8;
            pillar[i] = 255; pillar[i + 1] = 64; pillar[i + 2] = 160; pillar[i + 3] = open ? 0 : 255;
            wall[i] = 255; wall[i + 1] = 140; wall[i + 2] = 0; wall[i + 3] = 255;
            cobble[i] = 180; cobble[i + 1] = 150; cobble[i + 2] = 90; cobble[i + 3] = 255;
        }
    ck(png_write_rgba("/tmp/zel_satono_street/town/tiles/2/cell_02.png", pillar, 16, 16) == 0, "pillar hd");
    ck(png_write_rgba("/tmp/zel_satono_street/town/tiles/2/cell_03.png", wall, 16, 16) == 0, "wall hd");
    ck(png_write_rgba("/tmp/zel_satono_street/town/tiles/2/cell_04.png", cobble, 16, 16) == 0, "cobble hd");

    hd_reset();
    parallax_reset();
    parallax_set_enabled(1);
    parallax_set_sky(1);
    ck(hd_load(root) >= 3, "hd tiles load");
    ck(parallax_scan(root) >= 1 && parallax_for_town(2), "satono parallax loads");

    static TownMap map;
    static TownTiles tiles;
    static Town town;
    memset(&map, 0, sizeof map);
    memset(&tiles, 0, sizeof tiles);
    memset(&town, 0, sizeof town);
    map.width = 40;
    map.index = 2;                 /* Satono, even with the file flag clear */
    map.town_flags = 0;
    map.tileset = 2;
    memset(town.scr_copy, 0xFE, sizeof town.scr_copy);
    for (int r = 0; r < 8; r++)
        for (int k = 0; k < 8; k++) {
            tiles.cell[1].px[r][k] = (uint8_t)(FB_GT | 0);
            tiles.cell[2].px[r][k] = (uint8_t)(k < 4 ? (FB_GT | 0) : (FB_GT | 3));
            tiles.sky[2][r][k] = (uint8_t)(k < 4);
            tiles.cell[3].px[r][k] = (uint8_t)((r + k) & 1 ? (FB_GT | 0) : (FB_GT | 2));
            tiles.cell[4].px[r][k] = (uint8_t)(FB_GT | 6);
        }
    tiles.present[1] = tiles.present[2] = tiles.present[3] = tiles.present[4] = 1;
    for (int c = 4; c <= 9; c++) {
        for (int r = 0; r < 3; r++) map.grid[4 + c][r] = 2;
        for (int r = 3; r <= 6; r++)
            map.grid[4 + c][r] = (uint8_t)(c == 6 ? 2 : c == 8 ? 3 : 1);
        map.grid[4 + c][7] = 4;
    }
    town.map = &map;
    town.tiles = &tiles;
    town.hero_scr_col = -1;

    static uint8_t fb[FB_W * FB_H];
    parallax_arm(fb, FB_W, FB_H, PARALLAX_TOWN, 2, 0, 0, 0,
                 PARALLAX_SRC_X, PARALLAX_SRC_Y, PARALLAX_VIEW_W, parallax_town_rows());
    ck(parallax_hides_backdrop(), "satono is armed from its index, not the flag byte");
    town_render(fb, &town);

    int open_x = 48 + 4 * 8, pillar_x = 48 + 6 * 8, wall_x = 48 + 8 * 8, y = 102;
    ck(fb[y * FB_W + open_x] == 0, "an all-black opening below y 102 is a hole");
    ck(fb[y * FB_W + pillar_x] == 0, "a sky-masked black pixel beside a post is a hole");
    ck(fb[y * FB_W + pillar_x + 4] == (uint8_t)(FB_GT | 3), "the post itself stays");
    ck(fb[y * FB_W + wall_x] != 0 && fb[(y + 1) * FB_W + wall_x] != 0,
       "black dither in a wall is not a hole");
    ck(fb[134 * FB_W + open_x] == (uint8_t)(FB_GT | 6), "the cobble row stays");

    int ow = 0, oh = 0;
    const uint8_t *after = present_hd(fb, &ow, &oh);
    ck(ow == FB_W * 2 && oh == FB_H * 2, "hd scale 2, the release picture (got %dx%d)", ow, oh);
    int ax = open_x * 2, ay = y * 2;
    ck(after && after[(ay * ow + ax) * 3 + 1] == 190, "the opening shows the cave, not black");
    ck(after && after[(ay * ow + pillar_x * 2) * 3 + 1] == 190, "the gap beside the post shows the cave");
    ck(after && after[(ay * ow + (pillar_x + 4) * 2) * 3] == 255
          && after[(ay * ow + (pillar_x + 4) * 2) * 3 + 2] == 160,
       "the HD post is still the pink tile");
    ck(after && after[(ay * ow + wall_x * 2) * 3] == 255
          && after[(ay * ow + wall_x * 2) * 3 + 1] == 140,
       "the HD wall covers its dither and not the cave");
    save_zoom("/tmp/satono-street-after.png", after, ow, oh, 48 * 2, 70 * 2, 120 * 2, 80 * 2, 2);

    /* The pre-fix picture: sky pixels below y 102 put back to palette black,
     * and offered to HD the way the old note did.  Transparent HD texels then
     * leave that black in place. */
    static uint8_t before_fb[FB_W * FB_H];
    memcpy(before_fb, fb, sizeof before_fb);
    for (int c = 4; c <= 9; c++)
        for (int r = 3; r <= 6; r++) {
            int id = (c == 6) ? 2 : (c == 8) ? 3 : 1;
            for (int rr = 0; rr < 8; rr++)
                for (int k = 0; k < 8; k++)
                    before_fb[(78 + r * 8 + rr) * FB_W + 48 + c * 8 + k] = tiles.cell[id].px[rr][k];
        }
    hd_begin();
    for (int c = 4; c <= 9; c++)
        for (int r = 0; r < 8; r++) {
            int id = r < 3 ? 2 : r == 7 ? 4 : (c == 6) ? 2 : (c == 8) ? 3 : 1;
            uint8_t on[64], src[64];
            int any = 0;
            for (int i = 0; i < 64; i++) {
                int sky = r < 3 && tiles.sky[id][i / 8][i % 8];
                src[i] = tiles.cell[id].px[i / 8][i % 8];
                on[i] = (uint8_t)(src[i] != 0 && !sky);
                any |= on[i];
            }
            if (any)
                hd_note_drawn(HD_TOWN_TILE, 2, id, 48 + c * 8, 78 + r * 8, on, src, 0, 0, 0);
        }
    parallax_arm(before_fb, FB_W, FB_H, PARALLAX_TOWN, 2, 0, 0, 0,
                 PARALLAX_SRC_X, PARALLAX_SRC_Y, PARALLAX_VIEW_W, parallax_town_rows());
    int bw = 0, bh = 0;
    const uint8_t *before = present_hd(before_fb, &bw, &bh);
    ck(before && before[(ay * bw + ax) * 3] == 0 && before[(ay * bw + ax) * 3 + 1] == 0
          && before[(ay * bw + ax) * 3 + 2] == 0,
       "before the fix the opening is black");
    ck(before && before[(ay * bw + pillar_x * 2) * 3 + 1] == 0,
       "before the fix the gap beside the post is black");
    save_zoom("/tmp/satono-street-before.png", before, bw, bh, 48 * 2, 70 * 2, 120 * 2, 80 * 2, 2);

    /* An outdoor town with its own set keeps palette black below y 102. */
    static uint8_t out_fb[FB_W * FB_H];
    map.index = 1;
    map.town_flags = 0;
    parallax_arm(out_fb, FB_W, FB_H, PARALLAX_TOWN, 1, 0, 0, 0,
                 PARALLAX_SRC_X, PARALLAX_SRC_Y, PARALLAX_VIEW_W, parallax_town_rows());
    ck(parallax_hides_backdrop(), "muralla's set is armed");
    town_render(out_fb, &town);
    ck(out_fb[y * FB_W + pillar_x] == (uint8_t)(FB_GT | 0),
       "an outdoor town does not open sky-masked black below y 102");
    hd_reset();
    parallax_reset();
    parallax_set_sky(1);
}

static void t_logic(void)
{
    printf("logic           ");
    parallax_set_enabled(0);
    uint32_t off = physics_hash();
    parallax_set_enabled(1);
    uint32_t on = physics_hash();
    parallax_set_enabled(0);
    ck(off == on, "game_step hashes the same with parallax on (%08x %08x)", off, on);
    PaceResult a, b;
    static const uint8_t script[] = { 1, 1, 0, 2 };
    parallax_set_enabled(0);
    pace_run(2.0, 84.5, 1000.0 / 60.0, 1, script, 4, &a);
    parallax_set_enabled(1);
    pace_run(2.0, 84.5, 1000.0 / 60.0, 1, script, 4, &b);
    parallax_set_enabled(0);
    ck(a.hash == b.hash && a.logic_steps == b.logic_steps, "the frame-selftest replay is unchanged");
}

int main(void)
{
    t_towns();    printf("ok\n");
    t_parse();    printf("ok\n");
    t_math();     printf("ok\n");
    t_suppress(); printf("ok\n");
    t_paint();    printf("ok\n");
    t_muralla();  printf("ok\n");
    t_underground(); printf("ok\n");
    t_cave_holes();  printf("ok\n");
    t_satono_street(); printf("ok\n");
    t_logic();    printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
