/* test_video.c — the five video drivers as output stages (issue #32,
 * port/video.h, docs/VIDEO_DRIVERS.md).
 *
 * Two halves.  The first needs nothing but the port: the geometry of each
 * mode, the Hercules row map, and the pair-buffer -> screen conversions on a
 * synthetic framebuffer.  The second re-reads the colour tables out of
 * zeliard/GM{CGA,HGC,TGA}.BIN and zeliard/GAME.BIN and checks that the ones
 * compiled into port/video_*.c are byte-for-byte what the drivers carry — the
 * tables are the only thing in those files that could silently drift from the
 * originals.
 *
 * usage: test_video [GAMEDIR]                                              */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <utime.h>
#include "video.h"
#include "upscale.h"
#include "hd.h"
#include "png.h"
#include "video_gd.h"
#include "gd.h"
#include "sar.h"
#include "render.h"
#include "gfx.h"
#include "town.h"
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

static uint8_t fb[FB_W * FB_H];
static uint8_t rgb[VIDEO_MAX_W * VIDEO_MAX_H * 3];

static const uint8_t *px(int w, int x, int y) { return rgb + ((size_t)y * w + x) * 3; }
static int is(const uint8_t *p, int r, int g, int b) { return p[0] == r && p[1] == g && p[2] == b; }

/* ---------------------------------------------------------- the mode table */
static void t_modes(void)
{
    printf("modes           ");
    ck(video_mode_by_name("mcga") == VID_MCGA && video_mode_by_name("MCGA") == VID_MCGA,
       "--video mcga (either case)");
    ck(video_mode_by_name("cga") == VID_CGA && video_mode_by_name("cga2") == VID_CGA2,
       "cga and cga2 are separate modes of the one driver file");
    ck(video_mode_by_name("ega") == VID_EGA && video_mode_by_name("hgc") == VID_HGC,
       "ega, hgc");
    ck(video_mode_by_name("tandy") == VID_TANDY && video_mode_by_name("tga") == VID_TANDY,
       "tandy, and the RESOURCE.CFG spelling TGA");
    ck(video_mode_by_name("vga") < 0 && video_mode_by_name(NULL) < 0, "an unknown name is rejected");
    ck(!strcmp(video_mode_cfg(VID_HGC), "HGC") && !strcmp(video_mode_cfg(VID_TANDY), "TGA"),
       "the RESOURCE.CFG videoDrv spellings");

    /* docs/VIDEO_DRIVERS.md §1: the mode each driver's INT 10h call sets */
    struct { int m, w, h; const char *what; } geo[] = {
        { VID_MCGA,  320, 200, "mode 13h, 320x200x256" },
        { VID_CGA,   320, 200, "mode 5, 320x200x4" },
        { VID_CGA2,  640, 200, "mode 6, 640x200x2" },
        { VID_EGA,   640, 200, "mode Eh, 640x200x16" },
        { VID_HGC,   720, 348, "Hercules, 720x348 mono" },
        { VID_TANDY, 320, 200, "mode 9, Tandy 320x200x16" },
    };
    for (unsigned i = 0; i < sizeof geo / sizeof *geo; i++) {
        int w = 0, h = 0;
        video_size(geo[i].m, &w, &h);
        ck(w == geo[i].w && h == geo[i].h, "%s is %dx%d (got %dx%d)",
           geo[i].what, geo[i].w, geo[i].h, w, h);
    }
}

/* -------------------------------------------------- the conversions proper */
/* A pair index is l*8+r.  Fill the framebuffer with every one of the 64 and
 * check what each driver makes of it. */
static void fill_pairs(void)
{
    for (int y = 0; y < FB_H; y++)
        for (int x = 0; x < FB_W; x++)
            fb[y * FB_W + x] = (uint8_t)((y * FB_W + x) & 63);
}

static void t_mcga(void)
{
    printf("mcga            ");
    memset(fb, 0, sizeof fb);
    fb[0] = 0x09;                       /* (1,1) = plain white */
    fb[1] = 0x12;                       /* (2,2) = plain red   */
    fb[2] = 0x05;                       /* (0,5) = black + blue, the HUD digit box */
    video_to_rgb(VID_MCGA, fb, rgb);
    ck(is(px(320, 0, 0), PAL_RGB[9][0], PAL_RGB[9][1], PAL_RGB[9][2]),
       "MCGA is the identity: the byte in A000 indexes the A41B blend DAC");
    ck(is(px(320, 3, 0), 0, 0, 0), "pair 0 is black");
    ck(!is(px(320, 2, 0), 0, 0, 0), "pair 05 (blk+blu) is not black");
}

static void t_cga(void)
{
    printf("cga             ");
    /* the four mode-5 burst-off colours, from the four table entries that
     * produce them: (blk,blk)=0, (cyn,cyn)=1, (red,red)=2, (wht,wht)=3 */
    memset(fb, 0, sizeof fb);
    fb[0] = 0 * 8 + 0; fb[1] = 4 * 8 + 4; fb[2] = 2 * 8 + 2; fb[3] = 1 * 8 + 1;
    video_to_rgb(VID_CGA, fb, rgb);
    ck(is(px(320, 0, 0), 0x00, 0x00, 0x00), "CGA 0 is black");
    ck(is(px(320, 1, 0), 0x55, 0xFF, 0xFF), "CGA 1 is light cyan (burst off, intensity on)");
    ck(is(px(320, 2, 0), 0xFF, 0x55, 0x55), "CGA 2 is light red");
    ck(is(px(320, 3, 0), 0xFF, 0xFF, 0xFF), "CGA 3 is white");
    ck(VID_CGA_PAIR[0 * 8 + 5] == 0 && VID_CGA_PAIR[5 * 8 + 0] == 0,
       "blue blends to black on CGA (@290B row/column blu)");
    ck(VID_CGA_PAIR[1 * 8 + 1] == 3 && VID_CGA_PAIR[3 * 8 + 3] == 3,
       "white and green both come out white");

    /* mode 6: the same 2-bit value as two mono pixels, 640 wide */
    fill_pairs();
    video_to_rgb(VID_CGA2, fb, rgb);
    int bad = 0;
    for (int x = 0; x < FB_W; x++) {
        unsigned v = VID_CGA_PAIR[fb[x] & 63];
        if (!is(px(640, x * 2, 0), (v >> 1) & 1 ? 255 : 0, (v >> 1) & 1 ? 255 : 0, (v >> 1) & 1 ? 255 : 0)) bad++;
        if (!is(px(640, x * 2 + 1, 0), v & 1 ? 255 : 0, v & 1 ? 255 : 0, v & 1 ? 255 : 0)) bad++;
    }
    ck(bad == 0, "cga2 paints each 2-bit value as its own two mono pixels (%d wrong)", bad);
}

static void t_ega(void)
{
    printf("ega             ");
    /* [0x2044] is a `ret`, so the two halves of the pair stay two pixels */
    memset(fb, 0, sizeof fb);
    fb[0] = 2 * 8 + 3;                  /* left red, right green */
    video_to_rgb(VID_EGA, fb, rgb);
    ck(is(px(640, 0, 0), 0xAA, 0, 0), "EGA keeps the pair's left half: red");
    ck(is(px(640, 1, 0), 0x55, 0xFF, 0x55), "and its right half: green");
    /* the A409 block, decoded */
    struct { int c, r, g, b; const char *n; } want[] = {
        { 0, 0x00, 0x00, 0x00, "black (0)" },     { 1, 0xFF, 0xFF, 0xFF, "white (15)" },
        { 2, 0xAA, 0x00, 0x00, "red (4)" },       { 3, 0x55, 0xFF, 0x55, "light green (10)" },
        { 4, 0x55, 0xFF, 0xFF, "light cyan (11)" }, { 5, 0x00, 0x00, 0xAA, "blue (1)" },
        { 6, 0xFF, 0xFF, 0x55, "yellow (14)" },   { 7, 0xAA, 0x00, 0xAA, "magenta (5)" },
    };
    memset(fb, 0, sizeof fb);
    for (int c = 0; c < 8; c++) fb[c] = (uint8_t)(c * 9);
    video_to_rgb(VID_EGA, fb, rgb);
    for (unsigned i = 0; i < sizeof want / sizeof *want; i++)
        ck(is(px(640, want[i].c * 2, 0), want[i].r, want[i].g, want[i].b),
           "PC-88 colour %d is %s (GAME.BIN A409 palette register %02X)",
           want[i].c, want[i].n, VID_EGA_PALETTE[want[i].c]);
    ck(VID_EGA_PALETTE[0] == 0x00 && VID_EGA_PALETTE[1] == 0x3F && VID_EGA_PALETTE[7] == 0x2D,
       "the block is in PC-88 order, not IBM order");
}

static void t_hgc(void)
{
    printf("hgc             ");
    /* @2E11: line = 4*((y+28)/3) + (y+28)%3 */
    ck(video_hgc_line(0) == 37, "game row 0 lands on Hercules line 37 (got %d)", video_hgc_line(0));
    ck(video_hgc_line(1) == 38 && video_hgc_line(2) == 40 && video_hgc_line(3) == 41,
       "rows 1,2,3 -> lines 38,40,41");
    ck(video_hgc_line(199) == 302, "row 199 -> line 302 (got %d)", video_hgc_line(199));
    ck(video_hgc_line(199) - video_hgc_line(0) + 2 == 267,
       "200 game rows cover 267 Hercules lines");
    int b3 = 0;
    for (int y = 0; y < FB_H; y++) if (video_hgc_line(y) % 4 == 3) b3++;
    ck(b3 == 0, "the row helper never addresses bank 3 itself (%d rows did)", b3);

    memset(fb, 0, sizeof fb);
    for (int y = 0; y < FB_H; y++) fb[y * FB_W] = 1 * 8 + 1;     /* white: 2 bits = 11 */
    video_to_rgb(VID_HGC, fb, rgb);
    ck(is(px(720, 40, 37), 0xAA, 0xAA, 0xAA) && is(px(720, 41, 37), 0xAA, 0xAA, 0xAA),
       "a white pixel lights both mono pixels at the 40 px left margin");
    ck(is(px(720, 39, 37), 0, 0, 0), "and nothing inside the margin");
    ck(is(px(720, 40, 36), 0, 0, 0), "line 36 is above the game area");
    /* the bank-3 repeat: row 1 (line 38, b = 2) is written again on line 39 */
    ck(is(px(720, 40, 39), 0xAA, 0xAA, 0xAA) && !memcmp(px(720, 0, 38), px(720, 0, 39), 720 * 3),
       "line 39 repeats the b = 2 row above it (the bank-3 wrap)");
    ck(is(px(720, 40, 303), 0xAA, 0xAA, 0xAA), "the last repeat is line 303");
    ck(is(px(720, 40, 304), 0, 0, 0), "and nothing below it");
}

static void t_tandy(void)
{
    printf("tandy           ");
    memset(fb, 0, sizeof fb);
    fb[0] = 1 * 8 + 1; fb[1] = 3 * 8 + 3; fb[2] = 0;
    video_to_rgb(VID_TANDY, fb, rgb);
    ck(is(px(320, 0, 0), 0xFF, 0xFF, 0xFF), "white+white is colour F");
    ck(is(px(320, 1, 0), 0x55, 0xFF, 0x55), "green+green is colour A (light green)");
    ck(is(px(320, 2, 0), 0x00, 0x00, 0x00), "black+black is colour 0");
    ck(VID_TGA_PAIR[1 * 8 + 1] == 0xF && VID_TGA_PAIR[3 * 8 + 3] == 0xA
       && VID_TGA_PAIR[0] == 0x0, "the @2999 blend approximation on the fixed 16 colours");
}

/* ------------------------------- the tables, against the drivers themselves */
/* The drivers are loose files next to the .SAR archives, and a copy of the game
 * may hold them upper- or lower-cased; try both. */
static uint8_t *slurp(const char *dir, const char *name, size_t *len)
{
    char path[512], lower[64];
    size_t i = 0;
    for (; name[i] && i < sizeof lower - 1; i++)
        lower[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    lower[i] = 0;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(path, sizeof path, "%s/%s", dir, lower);
        f = fopen(path, "rb");
    }
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return NULL; }
    fclose(f);
    *len = (size_t)n;
    return b;
}

static void t_tables(const char *dir)
{
    printf("driver tables   ");
    size_t n = 0;
    /* every driver is loaded raw at BASE:2000, so file offset = addr - 0x2000 */
    struct { const char *file; unsigned addr; const uint8_t *have; const char *what; } t[] = {
        { "GMCGA.BIN", 0x290B, VID_CGA_PAIR, "GMCGA.BIN @290B pair -> 2 bpp" },
        { "GMHGC.BIN", 0x2994, VID_CGA_PAIR, "GMHGC.BIN @2994 (byte-identical to CGA's)" },
        { "GMTGA.BIN", 0x2999, VID_TGA_PAIR, "GMTGA.BIN @2999 pair -> 4 bpp" },
    };
    int any = 0;
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        uint8_t *b = slurp(dir, t[i].file, &n);
        if (!b) continue;
        any = 1;
        size_t off = t[i].addr - 0x2000;
        ck(off + 64 <= n && !memcmp(b + off, t[i].have, 64), "%s", t[i].what);
        free(b);
    }
    /* GAME.BIN is loaded at BASE:A000 (docs/ARCHITECTURE.md) */
    uint8_t *g = slurp(dir, "GAME.BIN", &n);
    if (g) {
        any = 1;
        size_t off = 0xA409 - 0xA000;
        ck(off + 17 <= n && !memcmp(g + off, VID_EGA_PALETTE, 17),
           "GAME.BIN @A409, the INT 10h AX=1002h palette block");
        free(g);
    }
    if (!any) printf("(GM*.BIN not available in %s: skipping the table check) ", dir);
}


/* The town's own tables (issue #34): gt*.bin's 64-entry tile/sprite pair tables
 * and the 16-entry tables inside ympd.bin / ckpd.bin, read back out of the
 * overlays themselves.  gt*.bin is ZELRES1[7..11] loaded at 3000; ympd/ckpd are
 * ZELRES2[8..9] loaded at 3300. */
static void t_town_tables(const char *dir)
{
    printf("town tables     ");
    struct { int arch, idx; unsigned org, addr; const uint8_t *have; size_t n; const char *what; } t[] = {
        { 0, 8,  0x3000, 0x3D0B, VID_GT_CGA, 64, "gtcga.bin @3D0B tile/sprite pair table" },
        { 0, 9,  0x3000, 0x3C24, VID_GT_CGA, 64, "gthgc.bin @3C24 (byte-identical to gtcga's)" },
        { 0, 10, 0x3000, 0x3DCB, VID_GT_TGA, 64, "gttga.bin @3DCB tile/sprite pair table" },
        { 1, 8,  0x3300, 0x3432, VID_YM_MTN_C, 16, "ympd.bin @3432 mountains, CGA/HGC" },
        { 1, 8,  0x3300, 0x357D, VID_YM_MTN_T, 16, "ympd.bin @357D mountains, Tandy" },
        { 1, 8,  0x3300, 0x36B6, VID_YM_GND_C, 16, "ympd.bin @36B6 ground strips, CGA/HGC" },
        { 1, 8,  0x3300, 0x38C7, VID_YM_GND_T0, 16, "ympd.bin @38C7 first ground strip, Tandy" },
        { 1, 8,  0x3300, 0x38D7, VID_YM_GND_T1, 16, "ympd.bin @38D7 second ground strip, Tandy" },
        { 1, 9,  0x3300, 0x3753, VID_CK_MTN_C, 16, "ckpd.bin @3753 ceiling, CGA/HGC" },
        { 1, 9,  0x3300, 0x38D0, VID_CK_MTN_T, 16, "ckpd.bin @38D0 ceiling, Tandy" },
        { 1, 9,  0x3300, 0x3497, VID_CK_GND_C, 16, "ckpd.bin @3497 ground strips, CGA/HGC" },
        { 1, 9,  0x3300, 0x3654, VID_CK_GND_T, 16, "ckpd.bin @3654 ground strips, Tandy" },
    };
    int any = 0;
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        size_t len = 0;
        uint8_t *b = sar_load(dir, t[i].arch, t[i].idx, 1, &len);
        if (!b) continue;
        any = 1;
        size_t off = t[i].addr - t[i].org;
        ck(off + t[i].n <= len && !memcmp(b + off, t[i].have, t[i].n), "%s", t[i].what);
        free(b);
    }
    if (!any) printf("(ZELRES not available in %s: skipping the table check) ", dir);

    /* what a tagged pixel becomes: gtcga's table, not GMCGA's, for a tile pixel,
     * and the painter's own table for a backdrop pixel */
    uint8_t o = 0;
    ck(VID_CGA_PAIR[0 * 8 + 2] == 2 && VID_GT_CGA[0 * 8 + 2] == 0, "blk+red is red in GMCGA's table but black in gtcga's");
    ck(video_town_pixel(VID_CGA, 100, FB_GT | 2, &o) && o == 0, "a tagged town tile pixel (blk+red) reads gtcga's table: black");
    ck(!video_town_pixel(VID_CGA, 100, 2, &o), "an untagged one is left to the driver's own table");
    ck(!video_town_pixel(VID_MCGA, 100, FB_GT | 2, &o) && !video_town_pixel(VID_EGA, 100, FB_BD_YM | 2, &o),
       "MCGA and EGA never recolour (the tag is masked away)");
    /* ympd mountains: pair (p2a p1a p2b p1b) = bits 5 3 2 0, the CGA table looks at the right half only */
    ck(video_town_pixel(VID_CGA, 50, FB_BD_YM | (1 << 5) | 1, &o) && o == VID_YM_MTN_C[9], "ympd mountain: index 1001");
    ck(video_town_pixel(VID_TANDY, 50, FB_BD_YM | (1 << 3) | (1 << 2), &o) && o == VID_YM_MTN_T[6], "ympd mountain (Tandy): index 0110");
    /* the two ground strips pack the same four bits differently and take different Tandy tables */
    ck(video_town_pixel(VID_TANDY, 142, FB_BD_YM | (1 << 5) | (1 << 1), &o) && o == VID_YM_GND_T0[4 | 2], "ympd first ground strip: bits 5 and 1 are w1a and w2b");
    ck(video_town_pixel(VID_TANDY, 150, FB_BD_YM | (1 << 4) | 1, &o) && o == VID_YM_GND_T1[8 | 1], "ympd second ground strip: bits 4 and 0 are w2a and w1b");
    ck(video_town_pixel(VID_CGA, 150, FB_BD_CK | (1 << 4) | (1 << 1), &o) && o == VID_CK_GND_C[4 | 1], "ckpd ground strips: bits 5 4 2 1");
}

/* The cutscene renderer's own tables (issue #34): each gd*.bin carries a
 * palette-setting routine of its own and video_gd.c reads the tables out of the
 * overlay, so check them back against the bytes at the addresses the routines
 * use (ZELRES1[1..4] loaded at 3000). */
static void t_gd_tables(const char *dir)
{
    printf("gd tables       ");
    static const struct { int mode, res; unsigned base; int ega; } M[] = {
        { VID_CGA, 2, 0x40FD, 0 }, { VID_HGC, 3, 0x4288, 0 }, { VID_TANDY, 4, 0x41E4, 0 }, { VID_EGA, 1, 0x416A, 1 },
    };
    int any = 0;
    for (unsigned i = 0; i < sizeof M / sizeof *M; i++) {
        size_t len = 0;
        uint8_t *b = sar_load(dir, 0, M[i].res, 1, &len);
        VideoGd v;
        if (!b) continue;
        any = 1;
        ck(video_gd_load(&v, M[i].mode, dir) == 0 && v.loaded, "%s: gd tables load", video_mode_name(M[i].mode));
        for (int rec = M[i].ega ? 0 : 1; rec < 10; rec++) {
            unsigned a = M[i].base + (M[i].ega ? 16u : 256u) * (unsigned)(M[i].ega ? rec : rec - 1);
            size_t n = M[i].ega ? 16 : 256;
            ck(a - 0x3000 + n <= len && !memcmp(M[i].ega ? v.regs[rec] : v.tbl[rec], b + (a - 0x3000), n),
               "%s record %d @%04X", video_mode_name(M[i].mode), rec, a);
        }
        free(b);
    }
    if (!any) { printf("(ZELRES not available in %s: skipping the gd table check) ", dir); return; }

    /* record 1 (the pendant, 2-plane): the table's own values, not the pair table's.
     * 3 = white in CGA / HGC, 0xF in Tandy; blk+blk is always black */
    VideoGd c, h, t, e;
    ck(!video_gd_load(&c, VID_CGA, dir) && !video_gd_load(&h, VID_HGC, dir) &&
       !video_gd_load(&t, VID_TANDY, dir) && !video_gd_load(&e, VID_EGA, dir), "all four load");
    ck(c.tbl[1][0x00] == 0 && c.tbl[1][0x11] == 2 && c.tbl[1][0x44] == 3 && c.tbl[1][0xFF] == 3, "gdcga record 1: 0x00 black, 0x11 red, 0x44 and 0xFF white");
    ck(!memcmp(c.tbl[1], h.tbl[1], 9 * 256), "gdcga and gdhgc carry byte-identical tables for records 1-9");
    ck(t.tbl[1][0x00] == 0 && t.tbl[1][0x44] == 0xF, "gdtga record 1: 0x00 black, 0x44 bright white");
    ck(e.regs[1][0] == 0x00 && e.regs[1][1] != 0 , "gdega record 1: colour 0 is register value 0");

    /* gd_putchar's colour is the driver's, not the pair's: gdcga maps 1 -> 5 -> pattern 0
     * (black), Tandy maps 0 -> 8 (dark grey); gdega has no such stage */
    ck(c.has_putc && c.putc[7] == 3 && c.putc[1] == 0 && c.putc[2] == 2 && c.putc[5] == 1, "gdcga putchar colours 7 / 1 / 2 / 5 = white, black, red, cyan");
    ck(h.has_putc && !memcmp(c.putc, h.putc, 8), "gdhgc's putchar colours are gdcga's");
    ck(t.has_putc && t.putc[0] == 8 && t.putc[7] == 15 && t.putc[1] == 9, "gdtga putchar colours 0 / 1 / 7 = 8, 9, 15");
    ck(!e.has_putc, "gdega draws text through GMEGA's own colour write");

    /* gdega's text is the 16-px font stream, one EGA pixel a bit: 'A' row 0 is 0x0300,
     * the two pixels 6 and 7 of the glyph = the pair at byte x+3, both nibbles lit */
    {
        static uint8_t gfb[320 * 200], gscr[0x10000];
        Gd g;
        if (!gd_init(&g, dir, gfb, gscr, NULL)) {
            ck(gd_set_wide_font(&g, dir) == 0 && g.use_wide, "the EGA font stream loads (16 B glyphs)");
            gd_putchar(&g, 'A', 7, 40, 10);
            ck(gfb[10 * 320 + 40 + 3] == 0x77 && gfb[10 * 320 + 40 + 2] == 0 && gfb[10 * 320 + 40 + 4] == 0,
               "'A' row 0 puts exactly pixels 6 and 7 of the 16-px glyph on the line");
            gfb[10 * 320 + 40 + 3] = 0x88;
            gd_putchar(&g, 'A', 7, 40, 10);
            ck(gfb[10 * 320 + 40 + 3] == 0xFF, "write mode 2, map mask 7: ink in the low three bits, plane 3 kept");
            gd_free(&g);
        }
    }

    /* the conversion: a frame of 0x44 pixels through each stage */
    static uint8_t fb[320 * 200], rgb[VIDEO_MAX_W * VIDEO_MAX_H * 3];
    memset(fb, 0x44, sizeof fb);
    video_gd_to_rgb(&c, 1, fb, NULL, rgb);
    ck(rgb[0] == 0xFF && rgb[1] == 0xFF && rgb[2] == 0xFF, "cga record 1, pair 0x44: white");
    video_gd_to_rgb(&h, 1, fb, NULL, rgb);
    ck(rgb[((size_t)video_hgc_line(0) * 720 + 40) * 3] == 0xAA, "hgc record 1, pair 0x44: lit");
    video_gd_to_rgb(&t, 1, fb, NULL, rgb);
    ck(rgb[0] == 0xFF && rgb[1] == 0xFF && rgb[2] == 0xFF, "tandy record 1, pair 0x44: bright white");
    video_gd_to_rgb(&e, 1, fb, NULL, rgb);
    ck(rgb[0] == rgb[3] && rgb[1] == rgb[4] && rgb[2] == rgb[5], "ega: both halves of pair 0x44 are the same colour");
    fb[0] = 0x10; fb[1] = 0x01;                 /* two different pixels: left/right halves split on EGA */
    video_gd_to_rgb(&e, 1, fb, NULL, rgb);
    ck(memcmp(rgb, rgb + 3, 3) != 0 || e.regs[1][1] == e.regs[1][0], "ega: pair 0x10 shows colour 1 left of colour 0");

    /* the intro's sand (gd_fx_sand): every build has the same 24 records' *shape*, but
     * gdcga / gdhgc carry their own 2 bpp ones, read here out of the overlays */
    {
        static const struct { int mode, res; unsigned pat, mode_b, border, spiral; } SD[] = {
            { VID_CGA, 2, 0x3945, 0x3AFC, 0x3A05, 0x3AC9 }, { VID_HGC, 3, 0x3A0B, 0x3BC2, 0x3ACB, 0x3B8F },
            { VID_TANDY, 4, 0x3A44, 0x3BFB, 0x3B04, 0x3BC8 }, { VID_EGA, 1, 0x39AC, 0x3B63, 0, 0x3B30 },
        };
        size_t ml = 0;
        uint8_t *mc = sar_load(dir, 0, 5, 1, &ml);
        if (mc) {
            const uint8_t *mpat = mc + (0x3A5F - 0x3000), *mborder = mc + (0x3B1F - 0x3000), *mspiral = mc + (0x3BE3 - 0x3000);
            for (unsigned i = 0; i < sizeof SD / sizeof *SD; i++) {
                size_t len = 0;
                uint8_t *b = sar_load(dir, 0, SD[i].res, 1, &len);
                if (!b) continue;
                const char *n = video_mode_name(SD[i].mode);
                if (SD[i].mode == VID_TANDY || SD[i].mode == VID_EGA) {
                    ck(!memcmp(b + SD[i].pat - 0x3000, mpat, 192), "%s: the sand's 24 records are gdmcga's", n);
                    ck(!memcmp(b + SD[i].mode_b - 0x3000, mc + 0x3C16 - 0x3000, 6), "%s: the sand's mode table is gdmcga's", n);
                } else {
                    ck(memcmp(b + SD[i].pat - 0x3000, mpat, 192), "%s: the sand's records are its own 2 bpp ones", n);
                    int diff = 0;
                    for (int k = 0; k < 192; k++) diff += b[SD[i].pat - 0x3000 + k] != mpat[k];
                    ck(diff == 79, "%s: 79 of 192 sand bytes differ from MCGA's (%d)", n, diff);
                }
                if (SD[i].border) ck(!memcmp(b + SD[i].border - 0x3000, mborder, 0xC4), "%s: the sand's border script is gdmcga's", n);
                ck(!memcmp(b + SD[i].spiral - 0x3000, mspiral, 51), "%s: the sand's spiral run lengths (51 bytes up to the 0) are gdmcga's", n);
                free(b);
            }
            free(mc);
        }
        VideoGd c2, h2;
        if (!video_gd_load(&c2, VID_CGA, dir) && !video_gd_load(&h2, VID_HGC, dir)) {
            size_t len = 0;
            uint8_t *bc = sar_load(dir, 0, 2, 1, &len), *bh = sar_load(dir, 0, 3, 1, &len);
            ck(c2.has_sand2 && h2.has_sand2 && bc && bh, "gdcga / gdhgc sand tables load");
            if (bc && bh) {
                ck(!memcmp(c2.sand_pat, bc + 0x3945 - 0x3000, 192) && !memcmp(c2.sand_mode, bc + 0x3AFC - 0x3000, 3), "gdcga sand tables read back");
                ck(!memcmp(h2.sand_pat, bh + 0x3A0B - 0x3000, 192) && !memcmp(h2.sand_mode, bh + 0x3BC2 - 0x3000, 3), "gdhgc sand tables read back");
                ck(!memcmp(c2.sand_pat, h2.sand_pat, 192), "the two builds carry the same 2 bpp records");
                ck(c2.sand_mode[0] == 0x00 && c2.sand_mode[1] == 0xAA && c2.sand_mode[2] == 0x55, "sand mode bytes 00 / AA / 55 (CGA)");
            }
            free(bc); free(bh);
            /* a sand tile: record 1 is AND 00 00 00 03 / OR 80 80 8A 88; the first row is byte 0x80 = pixels 2 0 0 0 */
            static uint8_t sfb[320 * 200], sscr[0x10000], srgb[VIDEO_MAX_W * VIDEO_MAX_H * 3];
            Gd g;
            if (!gd_init(&g, dir, sfb, sscr, NULL)) {
                g.vg = &c2;
                gd_set_palette(&g, 1);
                ck(gd_fx_sand(&g, 0) == 0, "the sand runs");
                ck(sfb[16 * 320 + 16] == SAND_PIN(2) && sfb[16 * 320 + 17] == SAND_PIN(0) &&
                   sfb[17 * 320 + 16] == SAND_PIN(2) && sfb[18 * 320 + 16] == SAND_PIN(2) && sfb[19 * 320 + 19] == SAND_PIN(0),
                   "CGA sand tile 1 at (16,16) is rows 80 80 8A 88 in 2-bit pixels (record 0, mode 00)");
                ck(sfb[18 * 320 + 18] == SAND_PIN(2) && sfb[19 * 320 + 16] == SAND_PIN(2) && sfb[19 * 320 + 18] == SAND_PIN(2),
                   "row 2 is 8A: pixels 2 0 2 2");
                /* a palette change never recolours it: pin 2 is red under every record */
                video_gd_to_rgb(&c2, 1, sfb, g.pin, srgb);
                uint8_t r1 = srgb[(16 * 320 + 16) * 3];
                video_gd_to_rgb(&c2, 7, sfb, g.pin, srgb);
                ck(srgb[(16 * 320 + 16) * 3] == r1, "a sand pixel keeps its colour when the record changes");
                g.vg = &h2;
                gd_set_palette(&g, 1);
                memset(sfb, 0, sizeof sfb);
                gd_fx_sand(&g, 1);
                ck(sfb[19 * 320 + 19] == SAND_PIN(2), "HGC sand variant 1 (mode AA): last pixel of row 3 = (03 & AA) | 88 -> 2");
                gd_free(&g);
            }
        }
    }
}

/* The dissolve of each driver (issue #118): the masks are read back out of the
 * GM*.BIN files, then the passes are checked on a frame of one colour. */
static int dsv_colour(int mode, uint8_t v)
{
    uint8_t bd;
    if (video_town_pixel(mode, 20, v, &bd)) return bd;
    return mode == VID_TANDY ? VID_TGA_PAIR[v & 63] : VID_CGA_PAIR[v & 63];
}

static void t_dissolve(const char *dir)
{
    printf("dissolve        ");
    static const struct { const char *file; unsigned at; size_t n; const void *have; } T[] = {
        { "GMCGA.BIN", 0x217F, 8,  VID_DSV_CGA }, { "GMHGC.BIN", 0x21D6, 8, VID_DSV_CGA },
        { "GMEGA.BIN", 0x21C0, 8,  VID_DSV_EGA }, { "GMTGA.BIN", 0x21A7, 16, VID_DSV_TGA },
    };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, T[i].file);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        uint8_t d[0x400];
        size_t n = fread(d, 1, sizeof d, f);
        fclose(f);
        if (n < T[i].at - 0x2000 + T[i].n) { n = 0; }
        else ck(!memcmp(d + T[i].at - 0x2000, T[i].have, T[i].n), "%s @%04X dissolve masks", T[i].file, T[i].at);
        (void)n;
    }
    static uint8_t fb[320 * 200], a[320 * 200];
    /* CGA / HGC / CGA2: pair 6 is colour 3 (white); the mask of a row is rotated left 3 bits a row */
    for (int m = VID_CGA; m <= VID_TANDY; m++) {
        if (m == VID_EGA) continue;
        int tandy = m == VID_TANDY;
        const uint8_t *pt = tandy ? VID_TGA_PAIR : VID_CGA_PAIR;
        uint8_t full = 0;
        for (int i = 0; i < 64; i++) if (pt[i] == (tandy ? 15 : 3)) { full = (uint8_t)i; break; }
        memset(fb, full, sizeof fb);
        video_dissolve_pass(m, fb, 0);
        const char *nm = video_mode_name(m);
        int ok = 1;
        /* row 14: mask FE (CGA/HGC, fields 3 3 3 2) / FFFC (Tandy, nibbles F C F F); row 15 is the same, row 16 rotated */
        static const int want_cga[3][4] = { {3,3,3,2}, {3,3,3,2}, {3,3,1,3} };
        static const int want_tga[3][4] = { {15,12,15,15}, {15,12,15,15}, {3,15,15,15} };   /* row 16: FFFC rol 6 = FF3F */
        int rows[3] = { 14, 15, 16 };
        for (int k = 0; k < 3; k++)
            for (int x = 0; x < 224; x++) {
                int c = dsv_colour(m, fb[rows[k] * 320 + 48 + x]);
                int w = tandy ? want_tga[k][x & 3] : want_cga[k][x & 3];
                if (c != w) ok = 0;
            }
        ck(ok, "%s pass 0: the byte/word mask picks the colour bits of each pixel", nm);
        /* outside the playfield nothing moves */
        ck(fb[14 * 320 + 47] == full && fb[14 * 320 + 272] == full && fb[13 * 320 + 100] == full && fb[158 * 320 + 100] == full,
           "%s: the dissolve stays inside x 48..271, rows 14..157", nm);
        /* cumulative and idempotent: passes 0..3 one by one == pass 3 alone */
        memset(fb, full, sizeof fb); memset(a, full, sizeof a);
        for (int n = 0; n < 4; n++) video_dissolve_pass(m, fb, n);
        video_dissolve_pass(m, a, 3);
        int same = 1;
        for (int y = 14; y < 158; y++)
            for (int x = 48; x < 272; x++)
                if (dsv_colour(m, fb[y * 320 + x]) != dsv_colour(m, a[y * 320 + x])) same = 0;
        ck(same, "%s: passes 0..3 in place show what pass 3 alone shows", nm);
        /* the last pass blanks the playfield completely */
        video_dissolve_pass(m, fb, 7);
        int blank = 1;
        for (int y = 14; y < 158; y++)
            for (int x = 48; x < 272; x++) if (dsv_colour(m, fb[y * 320 + x]) != 0) blank = 0;
        ck(blank, "%s: pass 7 clears every pixel", nm);
    }
    /* EGA: the mask is a bit mask over the EGA's half-pixels; the even rows rotate it, the odd rows do not (214E's
     * `rol al` instead of `rol ah`) */
    {
        memset(fb, 0x3F, sizeof fb);
        video_dissolve_pass(VID_EGA, fb, 0);                         /* 01: the right half of every 4th game pixel */
        ck(fb[14 * 320 + 48 + 3] == 0x38 && fb[14 * 320 + 48 + 2] == 0x3F && fb[14 * 320 + 48 + 7] == 0x38,
           "EGA pass 0 row 14: bit 0 = the right half of pixel x%%4 == 3");
        ck(fb[16 * 320 + 48 + 2] == 0x07 && fb[16 * 320 + 48 + 3] == 0x3F,
           "EGA pass 0 row 16: 01 rotated left 3 = 08 = the left half of pixel 2");
        ck(fb[17 * 320 + 48 + 3] == 0x38 && fb[17 * 320 + 48 + 2] == 0x3F && fb[15 * 320 + 48 + 3] == 0x38,
           "EGA pass 0 odd rows: the mask is never rotated");
        video_dissolve_pass(VID_EGA, fb, 7);
        int blank = 1;
        for (int y = 14; y < 158; y++)
            for (int x = 48; x < 272; x++) if (fb[y * 320 + x]) blank = 0;
        ck(blank && fb[14 * 320 + 47] == 0x3F, "EGA pass 7 (FF) clears the playfield and nothing else");
    }
}

/* The drivers all drew for a 4:3 monitor, so the presentation shape is not the
 * framebuffer shape (issue #43).  This is the only place the distinction is
 * asserted -- `make verify` deliberately never goes through it. */
static void t_display_aspect(void)
{
    printf("display aspect  ");
    static const struct { int mode; int fw, fh, dw, dh; } CASES[] = {
        {VID_MCGA,  320, 200, 320, 240},
        {VID_CGA,   320, 200, 320, 240},
        {VID_TANDY, 320, 200, 320, 240},
        {VID_CGA2,  640, 200, 640, 480},
        {VID_EGA,   640, 200, 640, 480},
        {VID_HGC,   720, 348, 720, 540},
    };
    for (unsigned i = 0; i < sizeof CASES / sizeof CASES[0]; i++) {
        int fw = 0, fh = 0, dw = 0, dh = 0;
        video_size(CASES[i].mode, &fw, &fh);
        video_display_size(CASES[i].mode, &dw, &dh);
        ck(fw == CASES[i].fw && fh == CASES[i].fh, "%s framebuffer %dx%d", video_mode_name(CASES[i].mode), fw, fh);
        ck(dw == CASES[i].dw && dh == CASES[i].dh, "%s presents at %dx%d (want %dx%d, 4:3)",
              video_mode_name(CASES[i].mode), dw, dh, CASES[i].dw, CASES[i].dh);
        ck(dw * 3 == dh * 4, "%s presentation is 4:3", video_mode_name(CASES[i].mode));
    }
}

static void t_upscale(void)
{
    printf("upscale         ");
    ck(upscale_by_name("none") == UPSCALE_NONE && upscale_by_name("xbr") == UPSCALE_XBR2, "names");
    ck(upscale_by_name("nope") < 0 && upscale_factor(UPSCALE_XBR4) == 4 && upscale_factor(UPSCALE_SCALE3X) == 3, "factor");
    uint8_t solid[4 * 4 * 3];
    memset(solid, 0, sizeof solid);
    for (int i = 0; i < 16; i++) { solid[i * 3] = 10; solid[i * 3 + 1] = 20; solid[i * 3 + 2] = 30; }
    for (int id = UPSCALE_SCALE2X; id <= UPSCALE_XBR4; id++) {
        int ow = 0, oh = 0;
        const uint8_t *o = upscale_apply(id, solid, 4, 4, &ow, &oh);
        int f = upscale_factor(id);
        ck(o && ow == 4 * f && oh == 4 * f, "%s size %dx%d", upscale_name(id), ow, oh);
        int same = 1;
        if (o) for (int i = 0; i < ow * oh; i++)
            if (o[i * 3] != 10 || o[i * 3 + 1] != 20 || o[i * 3 + 2] != 30) same = 0;
        ck(same, "%s leaves a solid colour untouched", upscale_name(id));
    }
    /* A one-pixel step.  scale2x turns the inner corner into the neighbour. */
    uint8_t step[3 * 3 * 3];
    memset(step, 0, sizeof step);
    for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) {
        uint8_t *p = step + (y * 3 + x) * 3;
        int on = x == 2 || y == 2;
        p[0] = on ? 255 : 0; p[1] = 0; p[2] = 0;
    }
    int ow = 0, oh = 0;
    const uint8_t *s2 = upscale_apply(UPSCALE_SCALE2X, step, 3, 3, &ow, &oh);
    ck(s2 && ow == 6 && oh == 6, "scale2x of a 3x3 is 6x6");
    /* Centre pixel (1,1) is black, with red to the right and below: E0 stays black, E1/E2/E3 go red. */
    if (s2) {
        const uint8_t *e0 = s2 + ((1 * 2) * 6 + (1 * 2)) * 3;
        const uint8_t *e3 = s2 + ((1 * 2 + 1) * 6 + (1 * 2 + 1)) * 3;
        ck(e0[0] == 0 && e3[0] == 255, "scale2x rounds the inner corner (e0 %d e3 %d)", e0[0], e3[0]);
    }
    uint8_t s2copy[6 * 6 * 3];
    if (s2) memcpy(s2copy, s2, sizeof s2copy);
    const uint8_t *xb = upscale_apply(UPSCALE_XBR2, step, 3, 3, &ow, &oh);
    ck(xb && ow == 6, "xbr2 runs");
    int differ = 0;
    if (s2 && xb) for (int i = 0; i < 6 * 6 * 3; i++) if (s2copy[i] != xb[i]) differ = 1;
    ck(differ, "xbr2 and scale2x disagree on a diagonal step");
}

static int write_solid_png(const char *path, int r, int g, int b)
{
    uint8_t pix[8 * 8 * 3];
    for (int i = 0; i < 64; i++) {
        pix[i * 3] = (uint8_t)r;
        pix[i * 3 + 1] = (uint8_t)g;
        pix[i * 3 + 2] = (uint8_t)b;
    }
    return png_write_rgb(path, pix, 8, 8);
}

static int rgb_eq(const uint8_t *rgb, int w, int x, int y, int r, int g, int b)
{
    const uint8_t *p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
    return p[0] == r && p[1] == g && p[2] == b;
}

static void t_hd(void)
{
    printf("hd override     ");
    hd_reset();
    ck(!hd_active(), "no art loaded");
    uint8_t tile[8 * 8 * 4];
    for (int i = 0; i < 64; i++) { tile[i * 4] = 255; tile[i * 4 + 1] = 0; tile[i * 4 + 2] = 0; tile[i * 4 + 3] = 255; }
    hd_add_rgba(HD_TILE, 0, 1, tile, 8, 8, 8);
    ck(hd_active(), "a registered cell activates the layer");
    uint8_t src[16 * 16 * 3];
    memset(src, 0, sizeof src);
    hd_begin();
    uint8_t mask[64];
    memset(mask, 1, sizeof mask);
    hd_note(HD_TILE, 0, 1, 0, 0, 8, 8, mask);
    int ow = 0, oh = 0;
    const uint8_t *out = hd_composite(src, 16, 16, &ow, &oh);
    ck(out && ow == 16 && oh == 16 && out[0] == 255 && out[1] == 0 && out[8 * 16 * 3] == 0,
       "the replacement paints its cell and leaves the rest");
    /* A sprite noted later, with no art, claims its pixels so the tile cannot cover them. */
    hd_begin();
    hd_note(HD_TILE, 0, 1, 0, 0, 8, 8, mask);
    uint8_t spr[64];
    memset(spr, 0, sizeof spr);
    spr[0] = 1;
    hd_note(HD_HERO, 0, 1, 0, 0, 8, 8, spr);
    out = hd_composite(src, 16, 16, &ow, &oh);
    ck(out && out[0] == 0, "a later sprite keeps the pixel the tile would have replaced (got %d)", out ? out[0] : -1);
    /* PNG round-trip through the reader the loader uses. */
    uint8_t pix[2 * 2 * 3] = { 1, 2, 3,  4, 5, 6,  7, 8, 9,  10, 11, 12 };
    const char *path = "/tmp/zel_png_rt.png";
    ck(png_write_rgb(path, pix, 2, 2) == 0, "png write");
    uint8_t *rgba = NULL; int w = 0, h = 0;
    ck(png_read_rgba(path, &rgba, &w, &h) == 0 && w == 2 && h == 2 && rgba && rgba[0] == 1 && rgba[3] == 255 && rgba[4] == 4,
       "png read");
    free(rgba);

    /* A 4x PNG whose texels alternate must come out as that checker.  Sampling
     * once per original pixel would paint each 4x4 block a single colour. */
    hd_reset();
    enum { CELL = 8, FACT = 4, ART = CELL * FACT };
    uint8_t *chk = (uint8_t *)malloc((size_t)ART * ART * 4);
    ck(chk != NULL, "checker buffer");
    if (chk) {
        for (int y = 0; y < ART; y++) for (int x = 0; x < ART; x++) {
            int on = ((x ^ y) & 1) == 0;
            uint8_t *p = chk + ((size_t)y * ART + x) * 4;
            p[0] = on ? 255 : 0;
            p[1] = 0;
            p[2] = on ? 0 : 255;
            p[3] = 255;
        }
        hd_add_rgba(HD_TILE, 0, 2, chk, ART, ART, CELL);
        free(chk);
    }
    uint8_t src8[CELL * CELL * 3];
    memset(src8, 1, sizeof src8);
    hd_begin();
    hd_note(HD_TILE, 0, 2, 0, 0, CELL, CELL, mask);
    out = hd_composite(src8, CELL, CELL, &ow, &oh);
    ck(out && ow == ART && oh == ART, "4x art presents at %dx%d", ow, oh);
    int checker = out && ow == ART && oh == ART;
    if (checker) {
        for (int y = 0; y < ART; y++) for (int x = 0; x < ART; x++) {
            int on = ((x ^ y) & 1) == 0;
            const uint8_t *p = out + ((size_t)y * ART + x) * 3;
            if (p[0] != (on ? 255 : 0) || p[1] != 0 || p[2] != (on ? 0 : 255)) checker = 0;
        }
    }
    ck(checker, "a 1-texel checker stays a checker at output resolution");
    /* One transparent texel in a masked sprite must not claim the pixel. */
    uint8_t *sprp = (uint8_t *)malloc((size_t)ART * ART * 4);
    ck(sprp != NULL, "sprite buffer");
    if (sprp) {
        for (int i = 0; i < ART * ART; i++) {
            sprp[i * 4] = 0; sprp[i * 4 + 1] = 200; sprp[i * 4 + 2] = 0; sprp[i * 4 + 3] = 255;
        }
        sprp[1 * 4 + 3] = 0; /* texel (1,0) */
        hd_add_rgba(HD_HERO, 0, 3, sprp, ART, ART, CELL);
        free(sprp);
    }
    hd_begin();
    hd_note(HD_TILE, 0, 2, 0, 0, CELL, CELL, mask);
    hd_note(HD_HERO, 0, 3, 0, 0, CELL, CELL, mask);
    out = hd_composite(src8, CELL, CELL, &ow, &oh);
    ck(out && out[0] == 0 && out[1] == 200 && out[2] == 0
          && out[3] == 0 && out[4] == 0 && out[5] == 255
          && out[6] == 0 && out[7] == 200 && out[8] == 0,
       "a transparent texel lets the checker behind show, and opaque texels cover it");

    /* Town ground strips and the hero hit-flash key.  Synthetic PNGs only. */
    ck((int)((PAL2BPP[0] - PAL2BPP[0]) / 16) == 0
        && (int)((PAL2BPP[1] - PAL2BPP[0]) / 16) == 1
        && (int)((PAL2BPP[2] - PAL2BPP[0]) / 16) == 2
        && (int)((PAL2BPP[3] - PAL2BPP[0]) / 16) == 3,
       "the hero colour-table index is the PAL2BPP row");
    {
        const char *root = "/tmp/zel_hd_hooks";
        char path[256];
        mkdir(root, 0755);
        snprintf(path, sizeof path, "%s/town", root); mkdir(path, 0755);
        snprintf(path, sizeof path, "%s/town/strip", root); mkdir(path, 0755);
        snprintf(path, sizeof path, "%s/hero", root); mkdir(path, 0755);
        snprintf(path, sizeof path, "%s/hero/flash", root); mkdir(path, 0755);
        int wrote = 1;
        for (int set = 0; set < 2; set++) {
            snprintf(path, sizeof path, "%s/town/strip/%d", root, set);
            mkdir(path, 0755);
            for (int j = 0; j < 14; j++) {
                int r = 20 + j * 12, g = set ? 160 : 30, b = 15 + set * 40;
                snprintf(path, sizeof path, "%s/town/strip/%d/cell_%02x.png", root, set, j);
                if (write_solid_png(path, r, g, b) != 0) wrote = 0;
            }
        }
        snprintf(path, sizeof path, "%s/town/strip/2", root); mkdir(path, 0755);
        snprintf(path, sizeof path, "%s/town/strip/2/cell_00.png", root);
        if (write_solid_png(path, 255, 0, 255) != 0) wrote = 0;
        snprintf(path, sizeof path, "%s/town/strip/0/cell_0e.png", root);
        if (write_solid_png(path, 255, 0, 255) != 0) wrote = 0;
        if (write_solid_png("/tmp/zel_hd_hooks/hero/cell_0a.png", 11, 22, 33) != 0) wrote = 0;
        if (write_solid_png("/tmp/zel_hd_hooks/hero/flash/cell_0a.png", 44, 55, 66) != 0) wrote = 0;
        if (write_solid_png("/tmp/zel_hd_hooks/hero/cell_0b.png", 77, 88, 99) != 0) wrote = 0;
        ck(wrote, "synthetic strip and hero PNGs written");
        hd_reset();
        int added = hd_load(root);
        ck(added == 14 * 2 + 3, "strip 00..0d and hero/flash parse; set 2 and cell 0e do not (%d)", added);

        static TownMap map;
        static TownTiles tiles;
        static Town town;
        TownBackdrop *bd = (TownBackdrop *)calloc(1, sizeof *bd);
        ck(bd != NULL, "backdrop buffer");
        if (bd) {
            memset(&map, 0, sizeof map);
            memset(&tiles, 0, sizeof tiles);
            memset(&town, 0, sizeof town);
            bd->loaded = 1;
            bd->back_y0 = 14;
            bd->back_y1 = 14;
            town.back = bd;
            town.map = &map;
            town.tiles = &tiles;
            town.hero_scr_col = -1;
            uint8_t *pic = (uint8_t *)malloc((size_t)FB_W * FB_H * 3);
            ck(pic != NULL, "composite buffer");
            if (pic) {
                memset(pic, 9, (size_t)FB_W * FB_H * 3);
                town.back_steps = 0;
                town_set_smooth(NULL);
                town_render(fb, &town);
                out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
                int aligned = out && ow == FB_W && oh == FB_H;
                if (aligned) {
                    for (int set = 0; set < 2 && aligned; set++) {
                        int y = set ? 150 : 142;
                        for (int j = 0; j < 14; j++) {
                            int r = 20 + j * 12, g = set ? 160 : 30, b = 15 + set * 40;
                            for (int copy = 0; copy < 2; copy++) {
                                int x = 48 + j * 8 + copy * 112;
                                if (!rgb_eq(out, FB_W, x, y, r, g, b)
                                    || !rgb_eq(out, FB_W, x + 7, y + 7, r, g, b))
                                    aligned = 0;
                            }
                        }
                    }
                }
                ck(aligned, "shift 0 puts each strip slice on its 8 px column, twice");

                town.back_steps = 1; /* y142 shifts by -8, y150 by -16 */
                town_render(fb, &town);
                memset(pic, 9, (size_t)FB_W * FB_H * 3);
                out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
                ck(out && rgb_eq(out, FB_W, 48, 142, 20 + 1 * 12, 30, 15)
                      && rgb_eq(out, FB_W, 48 + 104, 142, 20, 30, 15)
                      && rgb_eq(out, FB_W, 48 + 216, 142, 20, 30, 15)
                      && rgb_eq(out, FB_W, 48, 150, 20 + 2 * 12, 160, 55)
                      && rgb_eq(out, FB_W, 48 + 96, 150, 20, 160, 55),
                   "a negative shift wraps slices onto the left of the window");

                SmoothOfs sm;
                memset(&sm, 0, sizeof sm);
                sm.active = 1;
                sm.fx[1] = 4; /* y142 shift 4: the first slice starts at x 4 */
                town.back_steps = 0;
                town_set_smooth(&sm);
                town_render(fb, &town);
                town_set_smooth(NULL);
                memset(pic, 1, (size_t)FB_W * FB_H * 3);
                for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
                    pic[i * 3] = 1; pic[i * 3 + 1] = 2; pic[i * 3 + 2] = 3;
                }
                out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
                ck(out && rgb_eq(out, FB_W, 48, 142, 1, 2, 3)
                      && rgb_eq(out, FB_W, 51, 142, 1, 2, 3)
                      && rgb_eq(out, FB_W, 52, 142, 20, 30, 15)
                      && rgb_eq(out, FB_W, 48, 150, 20, 160, 55),
                   "a slice cut by the window keeps the original; the rest tracks the shift");
            }
            free(pic);
            free(bd);
        }

        hd_begin();
        uint8_t base[48 * 8 * 3];
        for (int i = 0; i < 48 * 8; i++) { base[i * 3] = 9; base[i * 3 + 1] = 9; base[i * 3 + 2] = 9; }
        uint8_t full[64];
        memset(full, 1, sizeof full);
        hd_note(HD_HERO, 0, 0x0a, 0, 0, 8, 8, full);
        hd_note(HD_HERO, 3, 0x0a, 8, 0, 8, 8, full);
        hd_note(HD_HERO, 3, 0x0b, 16, 0, 8, 8, full);
        hd_note(HD_HERO, 0, 0x0b, 24, 0, 8, 8, full);
        hd_note(HD_HERO, 1, 0x0a, 32, 0, 8, 8, full);
        hd_note(HD_HERO, 2, 0x0a, 40, 0, 8, 8, full);
        out = hd_composite(base, 48, 8, &ow, &oh);
        ck(out && rgb_eq(out, 48, 0, 0, 11, 22, 33) && rgb_eq(out, 48, 24, 0, 77, 88, 99),
           "hero/cell_ is colour table 0");
        ck(out && rgb_eq(out, 48, 8, 0, 44, 55, 66), "hero/flash/cell_ is colour table 3");
        ck(out && rgb_eq(out, 48, 16, 0, 9, 9, 9) && rgb_eq(out, 48, 32, 0, 9, 9, 9)
              && rgb_eq(out, 48, 40, 0, 9, 9, 9),
           "table 3 without a flash PNG, and tables 1 and 2, keep the original pixels");

        static Game game;
        static HeroGfx hero;
        memset(&game, 0, sizeof game);
        memset(&hero, 0, sizeof hero);
        hero.ncells = 0x10;
        hero.frame[0][0] = 0x0a;
        hero.cell[0x0a].mask[0][0] = 1;
        hero.cell[0x0b].mask[0][0] = 1;
        game.walk_in = 0x1A;
        game.walk_in_x = 48;
        uint8_t *screen = (uint8_t *)malloc((size_t)FB_W * FB_H * 3);
        ck(screen != NULL, "hero frame buffer");
        if (screen) {
            render_frame(fb, &game, &hero);
            for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
                screen[i * 3] = 9; screen[i * 3 + 1] = 9; screen[i * 3 + 2] = 9;
            }
            out = hd_composite(screen, FB_W, FB_H, &ow, &oh);
            ck(out && rgb_eq(out, FB_W, 48, 110, 11, 22, 33),
               "a normal hero frame notes table 0 and shows hero/cell_");
            game.hero_hit_flash = 0xFF;
            render_frame(fb, &game, &hero);
            out = hd_composite(screen, FB_W, FB_H, &ow, &oh);
            ck(out && rgb_eq(out, FB_W, 48, 110, 44, 55, 66),
               "a hit-flash frame notes table 3 and shows hero/flash/");
            hero.frame[0][0] = 0x0b;
            render_frame(fb, &game, &hero);
            out = hd_composite(screen, FB_W, FB_H, &ow, &oh);
            /* No matching PNG: the compositor leaves the caller's picture alone. */
            ck(!out || rgb_eq(out, FB_W, 48, 110, 9, 9, 9),
               "a hit-flash frame with no flash PNG does not show the normal cell");
            game.hero_hit_flash = 1;
            hero.frame[0][0] = 0x0a;
            render_frame(fb, &game, &hero);
            out = hd_composite(screen, FB_W, FB_H, &ow, &oh);
            int plain = !out || rgb_eq(out, FB_W, 48, 110, 9, 9, 9);
            game.hero_hit_flash = 2;
            render_frame(fb, &game, &hero);
            out = hd_composite(screen, FB_W, FB_H, &ow, &oh);
            ck(plain && (!out || rgb_eq(out, FB_W, 48, 110, 9, 9, 9)),
               "tables 1 and 2 keep the original pixels");
            free(screen);
        }
    }

    /* More cells than the old 4096 table.  Each is a 1x1 image; a few of them,
     * including ones past 4096, have to come back out of the hash. */
    hd_reset();
    {
        enum { N = 4097 };
        uint8_t px[4];
        for (int i = 0; i < N; i++) {
            px[0] = (uint8_t)(i & 255);
            px[1] = (uint8_t)((i >> 8) & 255);
            px[2] = 40;
            px[3] = 255;
            hd_add_rgba(HD_TILE, i >> 8, i & 255, px, 1, 1, 1);
        }
        static const int want[] = { 0, 1, 4095, 4096 };
        hd_begin();
        for (int k = 0; k < 4; k++) {
            int i = want[k];
            hd_note(HD_TILE, i >> 8, i & 255, k, 0, 1, 1, NULL);
        }
        uint8_t row[4 * 3];
        for (int i = 0; i < 4; i++) { row[i * 3] = 1; row[i * 3 + 1] = 2; row[i * 3 + 2] = 3; }
        out = hd_composite(row, 4, 1, &ow, &oh);
        int ok = out && ow == 4 && oh == 1;
        for (int k = 0; ok && k < 4; k++) {
            int i = want[k];
            ok = rgb_eq(out, 4, k, 0, i & 255, (i >> 8) & 255, 40);
        }
        ck(ok, "images past the old 4096 limit stay findable");
    }

    /* Screen row 17 slid down 4 px hangs halfway into the HUD (y 158). */
    hd_reset();
    {
        uint8_t red[8 * 8 * 4];
        for (int i = 0; i < 64; i++) { red[i * 4] = 255; red[i * 4 + 1] = 0; red[i * 4 + 2] = 0; red[i * 4 + 3] = 255; }
        hd_add_rgba(HD_TILE, 0, 1, red, 8, 8, 8);
        static Game g;
        static Tileset tiles;
        memset(&g, 0, sizeof g);
        memset(&tiles, 0, sizeof tiles);
        tiles.present[1] = 1;
        g.tiles = &tiles;
        g.bg_ring[(game_win(&g) + 17 * ring_w(&g) + 4) % ring_size(&g)] = 1;
        SmoothOfs sm;
        memset(&sm, 0, sizeof sm);
        sm.active = 1;
        sm.wy = 4;
        render_set_smooth(&sm);
        render_set_bg_only(1);
        render_frame(fb, &g, NULL);
        render_set_smooth(NULL);
        render_set_bg_only(0);
        uint8_t *pic = (uint8_t *)malloc((size_t)FB_W * FB_H * 3);
        ck(pic != NULL, "clip buffer");
        if (pic) {
            for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
                pic[i * 3] = 1; pic[i * 3 + 1] = 2; pic[i * 3 + 2] = 3;
            }
            out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
            int y = PF_Y + 17 * 8 + 4; /* 154: top of the slid tile */
            ck(out && rgb_eq(out, FB_W, 48, y, 255, 0, 0)
                  && rgb_eq(out, FB_W, 55, y + 3, 255, 0, 0)
                  && rgb_eq(out, FB_W, 48, y + 4, 1, 2, 3)
                  && rgb_eq(out, FB_W, 55, y + 7, 1, 2, 3),
               "a tile halfway under the playfield does not paint the HUD");
            free(pic);
        }
    }
    hd_reset();
}

/* Lazy decode must match handing the same pixels to hd_add_rgba, and .cache.bin
 * must come back with those pixels until a file changes. */
static void t_hd_lazy(void)
{
    printf("hd lazy         ");
    const char *root = "/tmp/zel_hd_lazy";
    char path[256];
    mkdir(root, 0755);
    snprintf(path, sizeof path, "%s/tiles", root); mkdir(path, 0755);
    snprintf(path, sizeof path, "%s/tiles/mpp1", root); mkdir(path, 0755);
    uint8_t red[32 * 32 * 3], green[32 * 32 * 3], blue[32 * 32 * 3];
    for (int i = 0; i < 32 * 32; i++) {
        red[i * 3] = 255; red[i * 3 + 1] = 0; red[i * 3 + 2] = 0;
        green[i * 3] = 0; green[i * 3 + 1] = 255; green[i * 3 + 2] = 0;
        blue[i * 3] = 0; blue[i * 3 + 1] = 0; blue[i * 3 + 2] = 255;
    }
    ck(png_write_rgb("/tmp/zel_hd_lazy/tiles/mpp1/cell_01.png", red, 32, 32) == 0
        && png_write_rgb("/tmp/zel_hd_lazy/tiles/mpp1/cell_02.png", green, 32, 32) == 0,
       "wrote two 32x32 cells");

    uint8_t *rgba = NULL; int w = 0, h = 0;
    ck(png_read_rgba("/tmp/zel_hd_lazy/tiles/mpp1/cell_01.png", &rgba, &w, &h) == 0 && w == 32,
       "eager decode");
    hd_reset();
    hd_add_rgba(HD_TILE, 0, 1, rgba, w, h, 8);
    free(rgba);
    uint8_t src[16 * 8 * 3];
    memset(src, 9, sizeof src);
    hd_begin();
    hd_note(HD_TILE, 0, 1, 0, 0, 8, 8, NULL);
    int ow = 0, oh = 0;
    const uint8_t *out = hd_composite(src, 16, 8, &ow, &oh);
    ck(out && ow == 64 && oh == 32 && rgb_eq(out, ow, 0, 0, 255, 0, 0),
       "eager composite is the 4x cell");

    hd_reset();
    int added = hd_load(root);
    ck(added == 2 && hd_decode_count() == 0 && !hd_cache_hit(),
       "indexing does not decode (%d added, %d decodes)", added, hd_decode_count());
    hd_begin();
    hd_note(HD_TILE, 0, 1, 0, 0, 8, 8, NULL);
    hd_note(HD_TILE, 0, 2, 8, 0, 8, 8, NULL);
    out = hd_composite(src, 16, 8, &ow, &oh);
    ck(out && ow == 64 && oh == 32 && rgb_eq(out, ow, 0, 0, 255, 0, 0)
          && rgb_eq(out, ow, 32, 0, 0, 255, 0),
       "lazy composite matches eager and the second cell");
    ck(hd_decode_count() == 2, "both cells decoded on use (%d)", hd_decode_count());

    hd_reset();
    added = hd_load(root);
    ck(added == 2 && hd_cache_hit() && hd_decode_count() == 0,
       "second load reads the pixel cache");
    hd_begin();
    hd_note(HD_TILE, 0, 1, 0, 0, 8, 8, NULL);
    hd_note(HD_TILE, 0, 2, 8, 0, 8, 8, NULL);
    out = hd_composite(src, 16, 8, &ow, &oh);
    ck(out && rgb_eq(out, ow, 0, 0, 255, 0, 0) && rgb_eq(out, ow, 32, 0, 0, 255, 0)
          && hd_decode_count() == 0,
       "cached pixels composite without another inflate");

    ck(png_write_rgb("/tmp/zel_hd_lazy/tiles/mpp1/cell_01.png", blue, 32, 32) == 0, "rewrote cell_01");
    struct utimbuf ub;
    ub.actime = ub.modtime = time(NULL) + 10;
    utime("/tmp/zel_hd_lazy/tiles/mpp1/cell_01.png", &ub);
    hd_reset();
    added = hd_load(root);
    ck(added == 2 && !hd_cache_hit(), "a changed file drops the cache");
    hd_begin();
    hd_note(HD_TILE, 0, 1, 0, 0, 8, 8, NULL);
    out = hd_composite(src, 16, 8, &ow, &oh);
    ck(out && rgb_eq(out, ow, 0, 0, 0, 0, 255), "the new pixels are the ones composited");
    hd_reset();
}

/* A 4x town: solid orange buildings.  The playfield in the output is
 * x 192..1088, y 56..632 (source 48..272, 14..158). */
static int orange_at(const uint8_t *rgb, int w, int h, int x, int y)
{
    return rgb && x >= 0 && y >= 0 && x < w && y < h && rgb_eq(rgb, w, x, y, 255, 96, 0);
}
static int orange_outside(const uint8_t *rgb, int w, int h, int x0, int y0, int x1, int y1)
{
    if (!rgb || w < 1 || h < 1) return -1;
    int n = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (x >= x0 && x < x1 && y >= y0 && y < y1) continue;
            if (rgb_eq(rgb, w, x, y, 255, 96, 0)) n++;
        }
    return n;
}
static int orange_count(const uint8_t *rgb, int w, int h)
{
    if (!rgb || w < 1 || h < 1) return -1;
    int n = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (rgb_eq(rgb, w, x, y, 255, 96, 0)) n++;
    return n;
}

static void t_hd_playfield(void)
{
    printf("hd playfield    ");
    hd_reset();
    enum { ART = 32 };
    uint8_t *art = (uint8_t *)malloc((size_t)ART * ART * 4);
    ck(art != NULL, "orange tile buffer");
    if (!art) { hd_reset(); return; }
    for (int i = 0; i < ART * ART; i++) {
        art[i * 4] = 255; art[i * 4 + 1] = 96; art[i * 4 + 2] = 0; art[i * 4 + 3] = 255;
    }
    hd_add_rgba(HD_TOWN_TILE, 0, 1, art, ART, ART, 8);
    free(art);

    static TownMap map;
    static TownTiles tiles;
    static Town town;
    memset(&map, 0, sizeof map);
    memset(&tiles, 0, sizeof tiles);
    memset(&town, 0, sizeof town);
    map.width = 40;
    map.tileset = 0;
    for (int c = 0; c < map.width; c++)
        for (int r = 0; r < TOWN_ROWS; r++) map.grid[c][r] = 1;
    for (int r = 0; r < 8; r++)
        for (int k = 0; k < 8; k++) tiles.cell[1].px[r][k] = 0x22;
    tiles.present[1] = 1;
    town.map = &map;
    town.tiles = &tiles;
    town.hero_scr_col = -1;
    memset(town.scr_copy, 0xFF, sizeof town.scr_copy);

    uint8_t *pic = (uint8_t *)malloc((size_t)FB_W * FB_H * 3);
    ck(pic != NULL, "rgb buffer");
    if (!pic) { hd_reset(); return; }
    const int x0 = PF_X * 4, y0 = PF_Y * 4;
    const int x1 = (PF_X + PF_W) * 4, y1 = (PF_Y + PF_H) * 4;
    /* Town row 0 sits at source y 78. */
    const int ty = 78 * 4;

    SmoothOfs sm;
    InterpFrac fr;
    int ow = 0, oh = 0;

    memset(&sm, 0, sizeof sm);
    town_set_smooth(NULL);
    interp_bind(NULL);
    town_render(fb, &town);
    hd_bind_indexed(fb, FB_W, FB_H);
    for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
        pic[i * 3] = 1; pic[i * 3 + 1] = 2; pic[i * 3 + 2] = 3;
    }
    const uint8_t *out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
    ck(out && ow == FB_W * 4 && oh == FB_H * 4, "4x frame is %dx%d", ow, oh);
    ck(orange_at(out, ow, oh, PF_X * 4, ty), "an aligned town tile is the orange replacement");
    ck(orange_outside(out, ow, oh, x0, y0, x1, y1) == 0,
       "an aligned frame keeps the orange inside the playfield (%d outside)",
       orange_outside(out, ow, oh, x0, y0, x1, y1));

    /* wx = -4 pulls column 0 to x 44 (four pixels in the left frame) and
     * column 28 to x 268 (four pixels in the right frame). */
    memset(&sm, 0, sizeof sm);
    sm.active = 1;
    sm.wx = -4;
    town_set_smooth(&sm);
    town_render(fb, &town);
    town_set_smooth(NULL);
    hd_bind_indexed(fb, FB_W, FB_H);
    out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
    ck(orange_outside(out, ow, oh, x0, y0, x1, y1) == 0,
       "a mid-scroll edge column does not paint the stone frame (%d outside)",
       orange_outside(out, ow, oh, x0, y0, x1, y1));
    ck(orange_at(out, ow, oh, PF_X * 4, ty), "the part of the left cell still in the window stays");
    ck(orange_at(out, ow, oh, 268 * 4, ty), "the part of the right cell still in the window stays");

    memset(&fr, 0, sizeof fr);
    fr.wx = -0.5;
    interp_bind(&fr);
    town_render(fb, &town);
    hd_bind_indexed(fb, FB_W, FB_H);
    out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
    interp_bind(NULL);
    ck(orange_outside(out, ow, oh, x0, y0, x1, y1) == 0,
       "a -0.5 source shift at 4x does not cross the left frame (%d outside)",
       orange_outside(out, ow, oh, x0, y0, x1, y1));
    ck(orange_at(out, ow, oh, PF_X * 4, ty), "the same shift still draws the cell inside the window");

    memset(&fr, 0, sizeof fr);
    fr.wx = 0.5;
    interp_bind(&fr);
    town_render(fb, &town);
    hd_bind_indexed(fb, FB_W, FB_H);
    out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
    interp_bind(NULL);
    ck(orange_outside(out, ow, oh, x0, y0, x1, y1) == 0,
       "a +0.5 source shift at 4x does not cross the right frame (%d outside)",
       orange_outside(out, ow, oh, x0, y0, x1, y1));
    ck(orange_at(out, ow, oh, 271 * 4 + 2, ty), "the shifted right edge that is still inside stays");

    /* Shop entry: the street was noted, then the playfield was replaced and
     * town_render was not called again.  The stale notes must not paint. */
    interp_bind(NULL);
    town_set_smooth(NULL);
    town_render(fb, &town);
    for (int y = PF_Y; y < PF_Y + PF_H; y++)
        for (int x = PF_X; x < PF_X + PF_W; x++) fb[y * FB_W + x] = 3;
    hd_bind_indexed(fb, FB_W, FB_H);
    for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
        pic[i * 3] = 0; pic[i * 3 + 1] = 0; pic[i * 3 + 2] = 180;
    }
    out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
    ck(orange_count(out, ow, oh) == 0, "a shop frame has no street HD tiles (%d orange)",
       orange_count(out, ow, oh));
    ck(out && rgb_eq(out, ow, PF_X * 4, ty, 0, 0, 180), "the shop picture shows through where the building was");

    /* A dialog covers part of the street.  Buildings beside the box stay. */
    for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
        pic[i * 3] = 1; pic[i * 3 + 1] = 2; pic[i * 3 + 2] = 3;
    }
    town_render(fb, &town);
    for (int y = 78; y < 86; y++)
        for (int x = 96; x < 128; x++) fb[y * FB_W + x] = 9;
    hd_bind_indexed(fb, FB_W, FB_H);
    out = hd_composite(pic, FB_W, FB_H, &ow, &oh);
    ck(!orange_at(out, ow, oh, 96 * 4, ty), "HD does not cover a box drawn over a town tile");
    ck(orange_at(out, ow, oh, PF_X * 4, ty), "a tile the box did not cover is still replaced");

    interp_bind(NULL);
    town_set_smooth(NULL);
    hd_bind_indexed(NULL, 0, 0);
    free(pic);
    hd_reset();
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "../zeliard";
    t_modes();   printf("ok\n");
    t_mcga();    printf("ok\n");
    t_cga();     printf("ok\n");
    t_ega();     printf("ok\n");
    t_hgc();     printf("ok\n");
    t_tandy();   printf("ok\n");
    t_display_aspect(); printf("ok\n");
    t_tables(dir); printf("ok\n");
    t_town_tables(dir); printf("ok\n");
    t_gd_tables(dir); printf("ok\n");
    t_dissolve(dir); printf("ok\n");
    t_upscale(); printf("ok\n");
    t_hd(); printf("ok\n");
    t_hd_lazy(); printf("ok\n");
    t_hd_playfield(); printf("ok\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
