/* test_interp.c — display rate vs logic rate.
 *
 * The picture may be drawn at vsync or at a requested rate.  The simulation
 * steps on the original clock either way, so a scripted replay hashes the same
 * after N seconds at frame_rate=original, vsync (60 Hz) and 144 Hz.  Alpha
 * stays inside [0, 1] and a teleport or a scene change snaps instead of
 * lerping.  Poses are not blended.  No game files.
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "interp.h"
#include "config.h"
#include "speed.h"
#include "hd.h"
#include "map.h"
#include "gfx.h"
#include "physics.h"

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

static int near(double a, double b) { return fabs(a - b) < 1e-9; }

static void t_alpha(void)
{
    printf("alpha           ");
    ck(near(interp_alpha(0, 84.5), 0), "the step's first instant is 0");
    ck(near(interp_alpha(84.5, 84.5), 1), "the step's end is 1");
    ck(near(interp_alpha(42.25, 84.5), 0.5), "halfway is 0.5");
    ck(near(interp_alpha(-10, 84.5), 0), "before the step clamps to 0");
    ck(near(interp_alpha(1000, 84.5), 1), "after the step clamps to 1");
    ck(near(interp_alpha(10, 0), 1), "a zero-length step is settled");
    for (double e = -20; e <= 200; e += 0.25) {
        double a = interp_alpha(e, 84.5);
        if (a < 0 || a > 1) { ck(0, "alpha %g out of [0,1] at elapsed %g", a, e); return; }
    }
    ck(1, "alpha stays inside [0,1] across the step");
}

static void t_snap(void)
{
    printf("snap            ");
    ck(!interp_snap(0, 1, 1, 8, 0, INTERP_SNAP_PX), "an 8 px step is a slide");
    ck(!interp_snap(0, 1, 1, 0, -16, INTERP_SNAP_PX), "two cells is still a slide");
    ck(interp_snap(0, 1, 1, 25, 0, INTERP_SNAP_PX), "25 px is a teleport");
    ck(interp_snap(0, 1, 1, 0, -40, INTERP_SNAP_PX), "a long fall off the window snaps");
    ck(interp_snap(1, 1, 1, 0, 0, INTERP_SNAP_PX), "an explicit flag snaps");
    ck(interp_snap(0, 1, 2, 0, 0, INTERP_SNAP_PX), "a scene change snaps");
    ck(interp_snap(0, 4, 9, 8, 0, INTERP_SNAP_PX), "a room change snaps even when the sprite barely moved");
    ck(near(interp_lerp(0, 8, 0.5, 0), 4), "a slide is halfway at alpha 0.5");
    ck(near(interp_lerp(0, 8, 0, 0), 0), "alpha 0 is the previous position");
    ck(near(interp_lerp(0, 8, 1, 0), 8), "alpha 1 is the current position");
    ck(near(interp_lerp(0, 80, 0.5, 1), 80), "a snapped jump draws the current position, not the midpoint");
    ck(near(interp_lerp(3, 11, 0.25, 0), 5), "quarter of an 8 px step is 2 px along");
    ck(interp_frame(1, 3) == 3, "the pose on screen is the current frame");
    ck(interp_frame(0, 0) == 0, "an unchanged pose stays");
}

static void t_split(void)
{
    printf("subpixel        ");
    int p = 0; double f = 0;
    interp_split(4.6, &p, &f);
    ck(p == 5 && near(f, -0.4), "4.6 splits to pixel 5 and -0.4 (got %d %g)", p, f);
    interp_split(-4.6, &p, &f);
    ck(p == -5 && near(f, 0.4), "-4.6 splits to pixel -5 and 0.4 (got %d %g)", p, f);
    interp_split(8, &p, &f);
    ck(p == 8 && near(f, 0), "a whole pixel has no fraction");
    ck(interp_output_shift(0, 4) == 0, "no fraction does not move the output");
    ck(interp_output_shift(0.5, 4) == 2, "half a source pixel is 2 output pixels at 4x");
    ck(interp_output_shift(0.4, 4) == 2, "0.4*4 rounds to 2 output pixels");
    ck(interp_output_shift(-0.4, 4) == -2, "a negative fraction shifts the other way");
    ck(interp_output_shift(0.5, 1) == 0, "at 1x a half pixel does not add a second step");
    ck(interp_output_shift(0.25, 2) == 1, "a quarter source pixel is one output pixel at 2x");
}

static void t_offsets(void)
{
    printf("offsets         ");
    SmoothOfs st;
    memset(&st, 0, sizeof st);
    st.active = 1;
    st.wx = 8;                  /* the cavern scrolled one cell */
    st.hy = -8;                 /* the hero rose one cell on screen */
    st.ox[3] = 8;               /* one enemy stepped */
    st.sx[1] = 16;              /* a shot moved two cells */
    st.fx[1] = 8;               /* town y142 strip, 8 px a scroll step */
    st.fx[2] = 16;              /* town y150 strip, 16 px */
    st.nx[2] = 8;
    SmoothOfs o;
    InterpFrac fr;
    interp_offsets(&st, 0, 0, 0.25, 0, &o, &fr);
    ck(o.wx == 6 && near(fr.wx, 0), "camera: 8 px at alpha 0.25 leaves 6 (got %d)", o.wx);
    ck(o.hy == -6, "hero: -8 px at alpha 0.25 leaves -6 (got %d)", o.hy);
    ck(o.ox[3] == 6 && o.sx[1] == 12, "enemy and shot follow their own deltas");
    ck(o.fx[1] == 6 && o.fx[2] == 12, "y142 leaves 6 and y150 leaves 12");
    ck(o.nx[2] == 6, "an NPC's own step is interpolated");
    interp_offsets(&st, 0, 0, 0.5, 1, &o, &fr);
    ck(o.wx == 0 && o.hy == 0 && o.ox[3] == 0 && near(fr.wx, 0) && !o.active,
       "a snap clears every offset");
    /* screen shake, if a channel is supplied: 6 px at t=0, halfway is 3, added on top */
    interp_offsets(&st, 6, -4, 0.5, 0, &o, &fr);
    ck(o.wx == 7 && o.hy == -6, "shake is added to the camera (got %d,%d)", o.wx, o.hy);
    ck(near(fr.shakex, 0) || fabs(fr.shakex) < 0.01, "a whole shake pixel leaves no fraction");
    interp_offsets(&st, 0, 0, 0.2, 0, &o, &fr);
    /* 8 * 0.8 = 6.4 -> pixel 6, fraction 0.4 */
    ck(o.wx == 6 && near(fr.wx, 0.4), "the cell blitter gets 6 and the output layer 0.4 (got %d %g)", o.wx, fr.wx);
    interp_bind(&fr);
    double fx, fy;
    interp_pen(IPEN_WORLD, 0, &fx, &fy);
    ck(near(fx, fr.wx) && near(fy, fr.wy), "the world pen is the camera fraction");
    interp_pen(IPEN_OBJ, 3, &fx, &fy);
    ck(near(fx, fr.ox[3]), "enemy 3's pen is its own fraction");
    interp_pen(IPEN_STRIP, 2, &fx, &fy);
    ck(near(fx, fr.fx[2]), "the y150 strip's pen is its own fraction");
    interp_pen(IPEN_NONE, 0, &fx, &fy);
    ck(fx == 0 && fy == 0, "the HUD pen does not move");
    interp_bind(NULL);
    interp_pen(IPEN_WORLD, 0, &fx, &fy);
    ck(fx == 0 && fy == 0, "an unbound pen is zero, which is the verify path");
}

static uint32_t mix(uint32_t h, uint32_t v) { h ^= v; return h * 16777619u; }

static uint32_t physics_replay(double present_ms, int interpolate)
{
    static Map map;
    static Tileset tiles;
    static char rows[MAP_ROWS][MAP_MAX_WIDTH + 1];
    static const char *ptr[MAP_ROWS];
    memset(&tiles, 0, sizeof tiles);
    static const uint8_t pass[24] = {0, 1, 2, 8, 0x0B, 0x0C};
    memcpy(tiles.lists, pass, 24);
    tiles.lists[0x18] = 0x0B; tiles.lists[0x1C] = 0x0C; tiles.lists[0x20] = 0x0D;
    for (int r = 0; r < MAP_ROWS; r++) {
        memset(rows[r], r >= 13 ? '6' : '.', 96);
        rows[r][96] = 0;
        ptr[r] = rows[r];
    }
    map_from_text(&map, 96, ptr);
    static Game g;
    game_init(&g, &map, &tiles);
    g.present = NULL;
    game_place(&g, 30, 10, 0);
    game_first_frame(&g);

    static const uint8_t script[] = {
        DIR_RIGHT, DIR_RIGHT, DIR_RIGHT, DIR_RIGHT, 0, DIR_UP, DIR_UP, 0, 0, DIR_LEFT
    };
    PaceClock clk;
    pace_clock_init(&clk, 5.0, 84.5, present_ms);
    uint32_t h = 2166136261u;
    int steps = 0;
    double alpha = 0;
    for (;;) {
        int ev = pace_clock_next(&clk, &alpha);
        if (ev < 0) break;
        if (ev == 1) {
            g.dirs = script[steps % (int)(sizeof script)];
            game_step(&g);
            steps++;
            h = mix(h, g.frame_no);
            h = mix(h, (uint32_t)game_hero_map_col(&g));
            h = mix(h, (uint32_t)game_hero_map_row(&g));
            h = mix(h, (uint32_t)g.scroll_col);
            h = mix(h, (uint32_t)g.scroll_row);
            h = mix(h, g.rng);
            h = mix(h, g.rng_calls);
            h = mix(h, g.vstate);
            h = mix(h, g.hero_anim);
            h = mix(h, g.hp);
            h = mix(h, g.dirs);
            h = mix(h, (uint32_t)g.hero_scr_col);
            h = mix(h, (uint32_t)g.hero_scr_row);
            for (int i = 0; i < g.nobj && i < 8; i++) {
                h = mix(h, g.obj[i].col);
                h = mix(h, g.obj[i].row);
                h = mix(h, g.obj[i].type);
            }
            (void)interpolate;          /* the present below is the only reader; logic ignores it */
        } else {
            /* a present: alpha is checked, the Game is not touched */
            if (alpha < 0 || alpha > 1) h ^= 0xDEAD;
            if (!interpolate) {
                /* settled picture: the caller would draw alpha 1, still without stepping */
            }
        }
    }
    return h;
}

static void t_pace(void)
{
    printf("logic identity  ");
    static const uint8_t script[] = { 1, 1, 1, 0, 2, 0, 8, 1 };
    PaceResult orig, vs, hz, still;
    pace_run(5.0, 84.5, 0, 0, script, (int)sizeof script, &orig);
    pace_run(5.0, 84.5, 1000.0 / 60.0, 1, script, (int)sizeof script, &vs);
    pace_run(5.0, 84.5, 1000.0 / 144.0, 1, script, (int)sizeof script, &hz);
    pace_run(5.0, 84.5, 1000.0 / 60.0, 0, script, (int)sizeof script, &still);
    fprintf(stderr, "FR original  logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            orig.logic_hz, orig.present_hz, orig.logic_steps, orig.presents, orig.hash);
    fprintf(stderr, "FR vsync     logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            vs.logic_hz, vs.present_hz, vs.logic_steps, vs.presents, vs.hash);
    fprintf(stderr, "FR 144       logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            hz.logic_hz, hz.present_hz, hz.logic_steps, hz.presents, hz.hash);
    ck(orig.logic_steps > 10, "the replay ran (%u steps)", orig.logic_steps);
    ck(orig.hash == vs.hash && vs.hash == hz.hash && hz.hash == still.hash,
       "logic hash matches original / vsync / 144 / interpolate-off (%08x %08x %08x %08x)",
       orig.hash, vs.hash, hz.hash, still.hash);
    ck(orig.logic_steps == vs.logic_steps && vs.logic_steps == hz.logic_steps,
       "the same number of logic steps were taken");
    ck(vs.presents > orig.presents && hz.presents > vs.presents,
       "vsync presents more than original and 144 presents more than vsync (%u %u %u)",
       orig.presents, vs.presents, hz.presents);
    ck(orig.alpha_ok && vs.alpha_ok && hz.alpha_ok, "every present alpha stayed in [0,1]");
    ck(orig.snap_ok && vs.snap_ok && hz.snap_ok, "teleports and scene changes snapped");
    ck(orig.anim_ok && vs.anim_ok && hz.anim_ok, "poses were not blended");
    ck(orig.logic_hz > 11.0 && orig.logic_hz < 12.5, "logic stays near 11.8 Hz (got %.3f)", orig.logic_hz);
    ck(vs.logic_hz > 11.0 && vs.logic_hz < 12.5, "vsync does not speed the logic (got %.3f)", vs.logic_hz);
    ck(hz.present_hz > 100 && vs.present_hz > 50 && vs.present_hz < 70,
       "present rate follows the display (60 -> %.2f, 144 -> %.2f)", vs.present_hz, hz.present_hz);

    uint32_t p0 = physics_replay(0, 0);
    uint32_t p1 = physics_replay(1000.0 / 60.0, 1);
    uint32_t p2 = physics_replay(1000.0 / 144.0, 1);
    uint32_t p3 = physics_replay(1000.0 / 60.0, 0);
    fprintf(stderr, "FR physics   original=%08x vsync=%08x hz144=%08x interp-off=%08x\n", p0, p1, p2, p3);
    ck(p0 == p1 && p1 == p2 && p2 == p3,
       "a real game_step replay hashes the same at every display rate");
}

static void t_config(void)
{
    printf("config          ");
    Config c;
    config_init(&c);
    ck(c.frame_rate_mode < 0 && c.interpolate < 0, "frame_rate and interpolate start unset");
    ck(config_set(&c, "frame_rate", "vsync") == 1 && c.frame_rate_mode == FR_VSYNC, "frame_rate=vsync");
    ck(config_set(&c, "frame_rate", "original") == 1 && c.frame_rate_mode == FR_ORIGINAL, "frame_rate=original");
    ck(config_set(&c, "frame_rate", "144") == 1 && c.frame_rate_mode == FR_HZ && c.frame_rate_hz == 144, "frame_rate=144");
    ck(config_set(&c, "frame_rate", "120") == 1 && c.frame_rate_hz == 120, "frame_rate=120");
    ck(config_set(&c, "frame_rate", "nope") == 0 && c.frame_rate_hz == 120, "an unknown word is refused");
    ck(config_set(&c, "frame_rate", "10") == 0 && c.frame_rate_hz == 120, "a rate below 15 is refused");
    ck(config_set(&c, "frame_rate", "1000") == 0, "a rate above 360 is refused");
    ck(config_set(&c, "interpolate", "off") == 1 && c.interpolate == 0, "interpolate=off");
    ck(config_set(&c, "interpolate", "on") == 1 && c.interpolate == 1, "interpolate=on");
    ck(config_set(&c, "interpolate", "maybe") == 0 && c.interpolate == 1, "interpolate refuses a non-boolean");
    char buf[512];
    config_render(&c, buf, sizeof buf);
    Config d;
    config_init(&d);
    config_parse(&d, buf);
    ck(d.frame_rate_mode == FR_HZ && d.frame_rate_hz == 120 && d.interpolate == 1,
       "frame_rate and interpolate round-trip");
    int mode = -1, hz = 0;
    ck(frame_rate_parse("vsync", &mode, &hz) && mode == FR_VSYNC, "parser accepts vsync");
    ck(frame_rate_parse("original", &mode, &hz) && mode == FR_ORIGINAL, "parser accepts original");
    ck(!frame_rate_parse("smooth", &mode, &hz) && mode == FR_ORIGINAL, "parser rejects an unknown word");
}

static void t_hd(void)
{
    printf("hd subpixel     ");
    hd_reset();
    uint8_t tile[16 * 16 * 4];
    for (int i = 0; i < 16 * 16; i++) {
        tile[i * 4] = 255; tile[i * 4 + 1] = 0; tile[i * 4 + 2] = 0; tile[i * 4 + 3] = 255;
    }
    hd_add_rgba(HD_HERO, 0, 1, tile, 16, 16, 8);   /* 2x replacement */
    uint8_t src[8 * 8 * 3];
    memset(src, 1, sizeof src);                    /* dim underlay */
    uint8_t mask[64];
    memset(mask, 1, sizeof mask);
    hd_begin();
    hd_note_frac(HD_HERO, 0, 1, 0, 0, 8, 8, mask, 0, 0, 1);
    int ow = 0, oh = 0;
    const uint8_t *out = hd_composite(src, 8, 8, &ow, &oh);
    ck(out && ow == 16 && oh == 16 && out[0] == 255, "a zero fraction paints the cell where the blitter did");
    hd_begin();
    hd_note_frac(HD_HERO, 0, 1, 0, 0, 8, 8, mask, 0.5, 0, 1);
    out = hd_composite(src, 8, 8, &ow, &oh);
    /* 0.5 source px * scale 2 = 1 output px.  Column 0 stays the underlay; column 1 is the sprite. */
    ck(out && ow == 16 && out[0] == 1 && out[3] == 255,
       "half a source pixel shifts a 2x sprite by one output pixel (px0=%d px1=%d)",
       out ? out[0] : -1, out ? out[3] : -1);
    hd_reset();

    /* An integer upscaler's grid: a sprite with no replacement art, snapped in
     * the 1x picture, slides by the fractional output pixels at 2x. */
    hd_begin();
    memset(mask, 1, sizeof mask);
    hd_note_frac(HD_HERO, 0, 2, 4, 4, 8, 8, mask, 0.5, 0, 1);
    enum { NW = 32, NH = 32 };
    static uint8_t big[NW * NH * 3];
    for (int y = 0; y < NH; y++)
        for (int x = 0; x < NW; x++) {
            int in = x >= 8 && x < 24 && y >= 8 && y < 24;
            uint8_t *p = big + (y * NW + x) * 3;
            p[0] = in ? 200 : 10; p[1] = in ? 0 : 10; p[2] = in ? 0 : 10;
        }
    const uint8_t *nudged = hd_subpix_nudge(big, NW, NH, 2);
    ck(nudged && nudged[(8 * NW + 8) * 3] == 10, "the trailing edge of a nudged sprite shows the background");
    ck(nudged && nudged[(8 * NW + 9) * 3] == 200, "half a source pixel is one output pixel at 2x (got %d)",
       nudged ? nudged[(8 * NW + 9) * 3] : -1);
    hd_reset();
}

/* The loader's clock, not the display's.  PIT divisor 0x13B1 is 236.7 Hz and a
 * step waits 4*FF33 of those ticks (fight.bin 7179).  FF33 5 is 20 ticks,
 * 11.83 Hz.  14.79 Hz is 16 ticks, FF33 4, which a window used to start at. */
static void t_rate(void)
{
    printf("wall clock      ");
    ck(SPEED_DEFAULT == 5 && SPEED_PLAYER_DEFAULT == SPEED_DEFAULT,
       "the window default is the loader's FF33 5");
    double def = SPEED_FRAME_MS(SPEED_DEFAULT);
    double expect = 1000.0 / def;
    ck(def > 84.4 && def < 84.6, "FF33 5 is 84.5 ms (20 ticks of 236.7 Hz)");
    ck(expect > 11.80 && expect < 11.87, "that is ~11.83 Hz, not 14.79 (got %.3f)", expect);
    ck(fabs(1000.0 / SPEED_FRAME_MS(4) - 236.7 / 16.0) < 0.02,
       "FF33 4 is the 16-tick rate the log was printing (%.3f Hz)", 1000.0 / SPEED_FRAME_MS(4));

    static const uint8_t script[] = { 1, 0, 2, 8 };
    /* original (one picture per step), vsync modelled at 60 Hz, a locked 60, and 144 */
    const double present_ms[4] = { 0, 1000.0 / 60.0, 1000.0 / 60.0, 1000.0 / 144.0 };
    uint32_t steps0 = 0;
    double hz0 = 0;
    for (int i = 0; i < 4; i++) {
        PaceResult r;
        pace_run(10.0, def, present_ms[i], present_ms[i] > 0, script, 4, &r);
        if (i == 0) { steps0 = r.logic_steps; hz0 = r.logic_hz; }
        ck(r.logic_steps == steps0, "display mode %d takes the same steps as original (%u vs %u)",
           i, r.logic_steps, steps0);
        ck(fabs(r.logic_hz - hz0) < 1e-6, "display mode %d stays on the logic clock", i);
    }
    ck(fabs(hz0 - expect) < 0.05, "10 s of steps measures the original rate (got %.3f, want %.3f)", hz0, expect);

    for (int sp = 1; sp <= 10; sp++) {
        double ms = SPEED_FRAME_MS(sp);
        double want = 1000.0 / ms;
        /* (steps-1)/window is the rate of the gaps, so it sits within one step of 1000/ms. */
        const double window = 20.0;
        PaceResult mode[4];
        for (int i = 0; i < 4; i++)
            pace_run(window, ms, present_ms[i], present_ms[i] > 0, script, 4, &mode[i]);
        int same = mode[0].logic_steps == mode[1].logic_steps
                && mode[1].logic_steps == mode[2].logic_steps
                && mode[2].logic_steps == mode[3].logic_steps;
        ck(same, "speed %d: original, vsync, 60 and 144 take the same steps", sp);
        ck(fabs(mode[0].logic_hz - want) < 1.0 / window + 0.001,
           "speed %d logic is its own 4*FF33 period (%.3f Hz, want %.3f)", sp, mode[0].logic_hz, want);
    }
}

int main(void)
{
    t_alpha();  printf("ok\n");
    t_snap();   printf("ok\n");
    t_split();  printf("ok\n");
    t_offsets(); printf("ok\n");
    t_pace();   printf("ok\n");
    t_rate();   printf("ok\n");
    t_config(); printf("ok\n");
    t_hd();     printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
