/* test_rpg.c — sage EXP, the character page, and the side-file bestiary.
 * Prints "rpg: N passed" so tools/check_counts.sh keeps counting the
 * original eighteen binaries. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "rpg.h"
#include "dash.h"
#include "physics.h"
#include "player.h"
#include "config.h"
#include "png.h"
#include "present.h"

static int passed, failed;

static void ck(int ok, const char *msg)
{
    if (ok) { passed++; return; }
    failed++;
    fprintf(stderr, "FAIL %s\n", msg);
}

static void fill(uint8_t *rgb, int w, int h, int r, int g, int b)
{
    for (int i = 0; i < w * h; i++) {
        rgb[i * 3] = (uint8_t)r;
        rgb[i * 3 + 1] = (uint8_t)g;
        rgb[i * 3 + 2] = (uint8_t)b;
    }
}

static int px_is(const uint8_t *rgb, int w, int x, int y, int r, int g, int b)
{
    const uint8_t *p = rgb + ((size_t)y * w + x) * 3;
    return p[0] == r && p[1] == g && p[2] == b;
}

static void test_tables(void)
{
    static Game g;
    memset(&g, 0, sizeof g);
    ck(rpg_exp_need(&g) == 50, "level 0 needs 50");
    ck(rpg_shown_level(&g) == 1, "shown level is [8D]+1");
    ck(strcmp(rpg_next_sage(&g), "Marid") == 0, "Marid is the first sage");
    g.level = 3;
    ck(rpg_exp_need(&g) == 420, "level 3 needs 420");
    ck(strcmp(rpg_next_sage(&g), "Yasmin") == 0, "Yasmin once Marid's cap is reached");
    g.level = 15;
    ck(rpg_exp_need(&g) == 60000, "level 15 needs 60000");
    g.level = 40;
    ck(rpg_exp_need(&g) == 60000, "past the table still uses the last threshold");
    g.level = 18;
    ck(strcmp(rpg_next_sage(&g), "Indihar") == 0, "Indihar after Saied's cap");
    g.level = 255;
    ck(rpg_next_sage(&g) == NULL, "no sage past 255");
    g.level = 0; g.exp = 49;
    ck(!rpg_sage_ready(&g), "49 is short of 50");
    g.exp = 50;
    ck(rpg_sage_ready(&g), "50 is a sage visit");

    g.sword = 1; g.level = 0; g.attack_bonus = 0; g.attack_type = 0;
    ck(rpg_attack(&g) == 1, "training sword at level 0 hits for 1");
    g.sword = 2; g.level = 2;
    ck(rpg_attack(&g) == 3, "wise sword + level/2");
    g.attack_bonus = 1;
    ck(rpg_attack(&g) == 6, "sabre oil doubles the slash");
    g.shield = 0;
    ck(rpg_touch_divisor(&g) == 1, "no shield takes the full touch");
    g.shield = 1; ck(rpg_touch_divisor(&g) == 4, "clay shield divides by 4");
    g.shield = 3; ck(rpg_touch_divisor(&g) == 8, "stone shield divides by 8");
    g.shield = 6; ck(rpg_touch_divisor(&g) == 16, "titanium shield divides by 16");
}

static void test_config(void)
{
    Config c;
    config_init(&c);
    ck(c.hud_exp == -1 && c.character_page == -1, "toggles start unset");
    ck(config_parse(&c, "hud_exp=on\ncharacter_page=off\n") == 2, "both toggles parse");
    ck(c.hud_exp == 1 && c.character_page == 0, "on and off stick");
    char out[512];
    config_render(&c, out, sizeof out);
    ck(strstr(out, "hud_exp=on\n") != NULL, "hud_exp=on is written");
    ck(strstr(out, "character_page=off\n") != NULL, "character_page=off is written");
    config_init(&c);
    ck(config_set(&c, "hud_exp", "maybe") == 0 && c.hud_exp == -1, "a bad value stays unset");
}

static void test_side_and_save(void)
{
    char dir[] = "/tmp/rpgtestXXXXXX";
    ck(mkdtemp(dir) != NULL, "temp dir");
    char ini[256];
    snprintf(ini, sizeof ini, "%s/zeliard.ini", dir);

    static Game g;
    memset(&g, 0, sizeof g);
    g.exp = 10;
    g.level = 1;
    memset(g.page, 0x5A, sizeof g.page);
    ck(player_save_usr(&g, dir, "HERO") == 0, "usr save writes");
    char usr[256];
    snprintf(usr, sizeof usr, "%s/HERO.usr", dir);
    uint8_t before[256], after[256];
    FILE *f = fopen(usr, "rb");
    ck(f && fread(before, 1, 256, f) == 256, "usr is 256 bytes");
    if (f) fclose(f);

    RpgSide s;
    memset(&s, 0, sizeof s);
    rpg_side_init(&s, ini);
    ck(strstr(s.path, "zeliard-rpg.dat") != NULL, "side file is not a usr");
    ck(strstr(s.path, "HERO.usr") == NULL, "side path is not the save");
    s.track = 1;
    rpg_bind(&s);
    rpg_note_kill(1, 2);
    rpg_note_kill(1, 2);
    rpg_note_kill(8, 4);
    rpg_note_kill(0, 0);
    rpg_note_kill(9, 1);
    ck(s.kills[0][2] == 2 && s.kills[7][4] == 1, "kills land on cavern and class");
    ck(g.exp == 10 && g.level == 1, "a kill note does not touch EXP or level");
    rpg_tick(&s, 5);
    ck(s.frames == 1 && s.msec_x10 == 5u * 169u, "one frame at speed 5");
    ck(rpg_side_save(&s) == 0, "side file saves");

    f = fopen(usr, "rb");
    ck(f && fread(after, 1, 256, f) == 256, "usr still 256 bytes");
    if (f) fclose(f);
    ck(memcmp(before, after, 256) == 0, "the usr bytes are unchanged");

    RpgSide t;
    memset(&t, 0, sizeof t);
    rpg_side_init(&t, ini);
    ck(rpg_side_load(&t) == 0, "side file loads");
    ck(t.kills[0][2] == 2 && t.kills[7][4] == 1 && t.frames == 1, "counts round-trip");
    char clock[16];
    rpg_play_time(&t, clock, sizeof clock);
    ck(strcmp(clock, "00:00:00") == 0, "one frame is under a second");

    rpg_bind(NULL);
    rpg_note_kill(1, 0);
    ck(s.kills[0][0] == 0, "an unbound note does not count");
    remove(s.path);
    remove(usr);
    rmdir(dir);
}

static void test_paint(void)
{
    enum { W = 320, H = 200 };
    static uint8_t src[W * H * 3], shot[W * H * 3];
    fill(src, W, H, 10, 20, 30);
    RpgView off = {0, 0, 1, NULL, NULL, 0, 0, 0};
    const uint8_t *same = rpg_paint(src, W, H, &off);
    ck(same == src, "a disabled paint returns the same buffer");
    ck(px_is(src, W, 7, 3, 10, 20, 30), "disabled paint does not write");

    static Game g;
    memset(&g, 0, sizeof g);
    g.level = 0; g.exp = 70; g.hp = 80; g.max_hp = 80;
    g.sword = 1; g.gold = 1200; g.almas = 40;
    g.magic_sel = 1; g.magic_count[0] = 6; g.magic_max[0] = 12;
    g.shield = 1; g.shield_hp = 40;
    g.page[P_SHIELD_MAX] = 80;
    g.page[0xA1] = 1;
    g.page[P_POTIONS] = 1;
    RpgSide side;
    memset(&side, 0, sizeof side);
    side.kills[0][0] = 3;
    side.msec_x10 = 3723000ull * 10;        /* 1:02:03 */

    memcpy(shot, src, sizeof shot);
    RpgView hud = {1, 0, 1, &g, &side, 0, 0, 0};
    const uint8_t *out = rpg_paint(shot, W, H, &hud);
    ck(out == shot, "the EXP readout is not a playfield chip");
    ck(px_is(shot, W, 53, 17, 10, 20, 30), "the playfield corner stays clear");

    RpgView page = {1, 1, 1, &g, &side, 0, 0, 0};
    const uint8_t *pg = rpg_paint(shot, W, H, &page);
    ck(!px_is(pg, W, 160, 100, 10, 20, 30), "the character page covers the middle");

    /* A 3x picture for the PR: integer blocks on a fake cavern. */
    enum { S = 3, DW = 320 * S, DH = 200 * S };
    uint8_t *big = malloc((size_t)DW * DH * 3);
    ck(big != NULL, "scale buffer");
    if (!big) return;
    for (int y = 0; y < DH; y++)
        for (int x = 0; x < DW; x++) {
            uint8_t *p = big + ((size_t)y * DW + x) * 3;
            int sy = y / S;
            p[0] = (uint8_t)(18 + sy / 8);
            p[1] = (uint8_t)(28 + (x / S) / 16);
            p[2] = (uint8_t)(sy > 150 ? 24 : 46);
        }
    DashFlags hf;
    DashPaint hp;
    DashLayout hl;
    int how = 0, hoh = 0;
    memset(&hf, 0, sizeof hf);
    memset(&hp, 0, sizeof hp);
    hf.scene = DASH_SCENE_CAVE;
    hf.hud_exp = 1;
    hp.level = rpg_shown_level(&g);
    hp.exp = g.exp;
    hp.need = rpg_exp_need(&g);
    dash_layout(DW, DH, &hf, &hl);
    const uint8_t *hpix = dash_compose(big, DW, DH, &hf, &hp, &how, &hoh);
    ck(hpix && hoh == DH + DASH_EXTRA * S && hl.slot[DASH_EXP].w > 0, "a scaled picture grows a dashboard");
    RpgView big_page = {0, 1, S, &g, &side, 0, 0, 0};
    uint8_t *pagebuf = malloc((size_t)DW * DH * 3);
    if (pagebuf) memcpy(pagebuf, big, (size_t)DW * DH * 3);
    const uint8_t *ppix = pagebuf ? rpg_paint(pagebuf, DW, DH, &big_page) : NULL;
    char shotdir[] = "/tmp/rpgshotXXXXXX";
    char hudpath[64], pagepath[64];
    int shot_ok = mkdtemp(shotdir) != NULL;
    if (shot_ok) {
        snprintf(hudpath, sizeof hudpath, "%s/hud.png", shotdir);
        snprintf(pagepath, sizeof pagepath, "%s/page.png", shotdir);
        shot_ok = png_write_rgb(hudpath, hpix, how, hoh) == 0
               && ppix && png_write_rgb(pagepath, ppix, DW, DH) == 0;
    }
    ck(shot_ok, "screenshots written");
    /* The PR copies these when the agent artifacts directory is present.
     * CI has no such directory; a failed copy is not a test failure. */
    if (access("/opt/cursor/artifacts", W_OK) == 0 && hpix && ppix) {
        png_write_rgb("/opt/cursor/artifacts/rpg-hud.png", hpix, how, hoh);
        png_write_rgb("/opt/cursor/artifacts/rpg-character.png", ppix, DW, DH);
    }
    /* A bar pixel is a solid scale-by-scale block, not a blend of its neighbours. */
    {
        int bx = hl.slot[DASH_EXP].x + 26 * S;
        int by = hl.slot[DASH_EXP].y + 3 * S;
        const uint8_t *a = hpix + ((size_t)by * how + bx) * 3;
        const uint8_t *b = hpix + ((size_t)by * how + bx + S - 1) * 3;
        const uint8_t *play = hpix + ((size_t)(17 * S) * how + (53 * S)) * 3;
        ck(a[0] == b[0] && a[1] == b[1] && a[2] == b[2], "dashboard bars are integer-scaled");
        ck(a[0] != play[0] || a[1] != play[1] || a[2] != play[2], "the EXP bar is not the playfield colour");
        ck(play[0] == (uint8_t)(18 + 17 / 8) && play[2] == 46, "the old chip corner is untouched");
    }
    free(pagebuf);
    free(big);
}

/* The player's Windows ini: the shipped comment block, then these keys,
 * CRLF, and no newline after the last line. None of the earlier keys may
 * swallow hud_exp / character_page. */
static const char USER_KEYS[] =
    "jump_height=6\n"
    "jump_couple=off\n"
    "scale=3\n"
    "fullscreen=0\n"
    "zoom=1\n"
    "smooth=0\n"
    "wide=0\n"
    "split_step=1\n"
    "smooth_lock=0\n"
    "fix_feather=0\n"
    "fast_talk=0\n"
    "modern_ui=0\n"
    "modern_controls=0\n"
    "legend_hide=1\n"
    "speed=5\n"
    "video=mcga\n"
    "filter=sharp-bilinear\n"
    "frame_rate=vsync\n"
    "interpolate=on\n"
    "parallax=on\n"
    "parallax_sky=on\n"
    "aspect=4:3\n"
    "music=1\n"
    "sfx=1\n"
    "speaker=0\n"
    "audio=adlib\n"
    "\n"
    "hud_exp=on\n"
    "character_page=on";

static char *to_crlf(const char *s, size_t *n_out)
{
    size_t n = strlen(s), extra = 0;
    for (size_t i = 0; i < n; i++) if (s[i] == '\n') extra++;
    char *o = malloc(n + extra + 1);
    if (!o) return NULL;
    size_t w = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n') o[w++] = '\r';
        o[w++] = s[i];
    }
    o[w] = 0;
    if (n_out) *n_out = w;
    return o;
}

static void test_user_ini(void)
{
    char dir[] = "/tmp/rpginiXXXXXX";
    ck(mkdtemp(dir) != NULL, "ini temp dir");
    char path[256];
    snprintf(path, sizeof path, "%s/zeliard.ini", dir);

    FILE *tmpl = fopen("../packaging/windows/zeliard.ini", "rb");
    ck(tmpl != NULL, "shipped Windows template");
    char header[8192];
    size_t hn = tmpl ? fread(header, 1, sizeof header - 1, tmpl) : 0;
    if (tmpl) fclose(tmpl);
    header[hn] = 0;
    ck(hn > 1000 && hn < sizeof header - 1, "template fits the old 8KB read");

    size_t kn = 0;
    char *keys = to_crlf(USER_KEYS, &kn);
    ck(keys != NULL && kn > 0 && keys[kn - 1] != '\n', "user keys have no final newline");
    FILE *f = fopen(path, "wb");
    ck(f != NULL, "write user ini");
    if (f) {
        /* template is LF; the player's save is CRLF. Mix both, as a hand edit of the zip does. */
        fwrite(header, 1, hn, f);
        fputc('\r', f); fputc('\n', f);
        fwrite(keys, 1, kn, f);          /* ends at character_page=on, no newline */
        fclose(f);
    }
    Config c;
    ck(config_load(&c, path) == 0, "load the player's file");
    ck(c.hud_exp == 1, "hud_exp=on survived the template and CRLF");
    ck(c.character_page == 1, "character_page=on is the last line, with no newline");
    ck(c.modern_ui == 0 && c.modern_controls == 0, "modern_ui=0 and modern_controls=0 parsed");
    ck(c.legend_hide == 1 && c.split_step == 1 && c.smooth_lock == 0, "legend, split and lock parsed");
    ck(strcmp(c.filter, "sharp-bilinear") == 0, "filter=sharp-bilinear parsed");
    ck(c.music == 1 && strcmp(c.audio, "adlib") == 0, "music=1 and audio=adlib parsed");
    ck(c.jump_height == 6 && c.zoom == 1 && c.parallax == 1, "jump, zoom and parallax parsed");
    free(keys);

    /* A [jump] section does not hide a key typed under it. */
    config_init(&c);
    config_parse(&c, "[jump]\r\nhud_exp=on\r\ncharacter_page=on");
    ck(c.hud_exp == 1 && c.character_page == 1, "keys under [jump] still parse");

    /* Longer than the old 8192-byte read: the two keys are past that cut. */
    snprintf(path, sizeof path, "%s/long.ini", dir);
    f = fopen(path, "wb");
    ck(f != NULL, "write the long ini");
    if (f) {
        for (int i = 0; i < 400; i++)
            fputs("# a comment line long enough that the tail used to be cut off\r\n", f);
        fputs("hud_exp=on\r\ncharacter_page=on", f);   /* no final newline */
        fclose(f);
    }
    ck(config_load(&c, path) == 0, "load the long ini");
    ck(c.hud_exp == 1 && c.character_page == 1, "keys past 8KB are still read");

    remove(path);
    snprintf(path, sizeof path, "%s/zeliard.ini", dir);
    remove(path);
    rmdir(dir);
}

static void test_dashboard(void)
{
    static const int sizes[][2] = {
        { 320, 200 }, { 384, 200 }, { 384, 248 }, { 592, 280 }, { 640, 200 }, { 640, 400 }
    };
    DashFlags on, off;
    char msg[96];
    memset(&on, 0, sizeof on);
    on.hud_exp = on.stamina = on.elemental = on.bounty = on.puzzle = 1;
    memset(&off, 0, sizeof off);
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        int sw = sizes[i][0], sh = sizes[i][1];
        DashLayout intro, play, town, quiet;
        on.scene = DASH_SCENE_OTHER;
        dash_layout(sw, sh, &on, &intro);
        snprintf(msg, sizeof msg, "intro does not grow %dx%d", sw, sh);
        ck(!intro.active && intro.extra == 0, msg);
        snprintf(msg, sizeof msg, "intro hides every opt-in slot at %dx%d", sw, sh);
        ck(intro.slot[DASH_STAM].w == 0 && intro.slot[DASH_EXP].w == 0
           && intro.slot[DASH_BADGE].w == 0 && intro.slot[DASH_PROMPT].w == 0, msg);
        snprintf(msg, sizeof msg, "intro layout is clear at %dx%d", sw, sh);
        ck(dash_layout_clear(&intro), msg);
        for (int scene = DASH_SCENE_CAVE; scene <= DASH_SCENE_TOWN; scene++) {
            DashLayout *L;
            int zx, zy, zw, zh;
            on.scene = scene;
            dash_layout(sw, sh, &on, scene == DASH_SCENE_CAVE ? &play : &town);
            L = scene == DASH_SCENE_CAVE ? &play : &town;
            snprintf(msg, sizeof msg, "play grows %dx%d scene %d", sw, sh, scene);
            ck(L->active && L->extra > 0 && L->out_h == sh + L->extra, msg);
            snprintf(msg, sizeof msg, "slots do not overlap at %dx%d scene %d", sw, sh, scene);
            ck(dash_layout_clear(L), msg);
            present_overlay_box(L->out_w, L->out_h, L->extra, &zx, &zy, &zw, &zh);
            snprintf(msg, sizeof msg, "stored zoom crop matches present at %dx%d", sw, sh);
            ck(zx == L->zoom.x && zy == L->zoom.y && zw == L->zoom.w && zh == L->zoom.h, msg);
        }
        snprintf(msg, sizeof msg, "cave and town share the dashboard at %dx%d", sw, sh);
        ck(play.slot[DASH_LIFE].x == town.slot[DASH_LIFE].x
           && play.slot[DASH_GOLD].y == town.slot[DASH_GOLD].y
           && play.slot[DASH_STAM].y == town.slot[DASH_STAM].y, msg);
        off.scene = DASH_SCENE_CAVE;
        off.hud_exp = off.stamina = off.elemental = off.bounty = off.puzzle = 0;
        dash_layout(sw, sh, &off, &quiet);
        snprintf(msg, sizeof msg, "flags off keep %dx%d", sw, sh);
        ck(!quiet.active && quiet.extra == 0, msg);
        snprintf(msg, sizeof msg, "classic gauges stay put at %dx%d", sw, sh);
        ck(quiet.slot[DASH_LIFE].x == play.slot[DASH_LIFE].x
           && quiet.slot[DASH_LIFE].y == play.slot[DASH_LIFE].y
           && quiet.slot[DASH_SHIELD].x == play.slot[DASH_SHIELD].x, msg);
    }
    {
        uint8_t src[320 * 200 * 3];
        DashPaint paint;
        int ow = 0, oh = 0;
        memset(src, 40, sizeof src);
        memset(&paint, 0, sizeof paint);
        on.scene = DASH_SCENE_OTHER;
        const uint8_t *same = dash_compose(src, 320, 200, &on, &paint, &ow, &oh);
        ck(same == src && ow == 320 && oh == 200, "intro compose returns the same buffer");
        on.scene = DASH_SCENE_CAVE;
        paint.level = 1;
        paint.exp = 0;
        paint.need = 50;
        paint.stam_fill = 100;
        paint.stam_r = 70; paint.stam_g = 200; paint.stam_b = 120;
        paint.burn = 1;
        paint.prompt = "[B] Bounty Board";
        const uint8_t *band = dash_compose(src, 320, 200, &on, &paint, &ow, &oh);
        ck(band != src && oh == 200 + DASH_EXTRA && ow == 320, "play compose grows the picture");
        ck(src[0] == 40, "compose does not write the caller's buffer");
        ck(band[(17 * 320 + 53) * 3] == 40, "compose leaves the playfield");
        DashLayout L;
        dash_layout(320, 200, &on, &L);
        DashRect bar;
        ck(dash_stam_bar(&L, &bar), "the stamina meter has a rect");
        ck(band[(bar.y * 320 + bar.x) * 3 + 1] == 200, "the stamina meter is filled");
        ck(band[(L.slot[DASH_EXP].y * 320 + L.slot[DASH_EXP].x + 30) * 3] != 40, "the EXP bar is drawn");
        ck(band[((L.slot[DASH_BADGE].y + 1) * 320 + L.slot[DASH_BADGE].x + 1) * 3] == 255
           && band[((L.slot[DASH_BADGE].y + 1) * 320 + L.slot[DASH_BADGE].x + 1) * 3 + 1] == 70,
           "burn lights its badge");
    }
}

int main(void)
{
    test_tables();
    test_config();
    test_user_ini();
    test_side_and_save();
    test_paint();
    test_dashboard();
    printf("rpg: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
