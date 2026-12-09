/* test_parallax.c — layer files, scroll math, and backdrop suppression.
 * Synthetic pixels only.  No game art. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "parallax.h"
#include "config.h"
#include "png.h"
#include "map.h"
#include "gfx.h"
#include "physics.h"
#include "interp.h"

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
    ck(s.layer[0].repeat_x == 1 && near(s.layer[0].autoscroll, 12.5), "repeat and autoscroll");
    ck(s.layer[0].alpha == 128 && s.layer[0].blend == PARALLAX_BLEND_ADD, "alpha 0.5 and additive blend");
    ck(s.layer[0].author_scale == 4, "scale 4");
    ck(near(s.layer[1].factor, 0.5) && s.layer[1].repeat_x == 0 && s.layer[1].alpha == 128,
       "the near layer");
    ck(parallax_parse(&s, "# nothing\n") < 0, "a file with no layer is refused");
    Config c;
    config_init(&c);
    ck(c.parallax < 0, "parallax starts unset, which means on when a set exists");
    ck(config_set(&c, "parallax", "off") == 1 && c.parallax == 0, "parallax=off");
    ck(config_set(&c, "parallax", "on") == 1 && c.parallax == 1, "parallax=on");
    ck(config_set(&c, "parallax", "maybe") == 0 && c.parallax == 1, "a bad value is refused");
    char buf[512];
    config_render(&c, buf, sizeof buf);
    Config d;
    config_init(&d);
    config_parse(&d, buf);
    ck(d.parallax == 1, "parallax round-trips");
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
    t_logic();    printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
