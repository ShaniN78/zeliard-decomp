/* test_bounty.c — town bounty board. Prints "bounty: N passed" so
 * tools/check_counts.sh keeps counting the original eighteen binaries. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "bounty.h"
#include "config.h"
#include "dash.h"
#include "physics.h"
#include "player.h"
#include "present.h"
#include "boss.h"

static int passed, failed;

static void ck(int ok, const char *msg)
{
    if (ok) { passed++; return; }
    failed++;
    fprintf(stderr, "FAIL %s\n", msg);
}

static void enable(Bounty *b)
{
    bounty_init(b);
    bounty_set_enabled(b, 1);
}

static int changed_outside(const uint8_t *a, const uint8_t *b, int w, int h,
                           int x, int y, int rw, int rh)
{
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++) {
            if (xx >= x && xx < x + rw && yy >= y && yy < y + rh) continue;
            const uint8_t *p = a + ((size_t)yy * w + xx) * 3;
            const uint8_t *q = b + ((size_t)yy * w + xx) * 3;
            if (p[0] != q[0] || p[1] != q[1] || p[2] != q[2]) return 1;
        }
    return 0;
}
static int changed_inside(const uint8_t *a, const uint8_t *b, int w,
                          int x, int y, int rw, int rh)
{
    for (int yy = y; yy < y + rh; yy++)
        for (int xx = x; xx < x + rw; xx++) {
            const uint8_t *p = a + ((size_t)yy * w + xx) * 3;
            const uint8_t *q = b + ((size_t)yy * w + xx) * 3;
            if (p[0] != q[0] || p[1] != q[1] || p[2] != q[2]) return 1;
        }
    return 0;
}

static void test_catalogue(void)
{
    ck(bounty_count() == 32, "32 contracts");
    for (int r = 0; r < 8; r++) {
        int hunt = 0, elite = 0, relic = 0, surv = 0;
        for (int id = 0; id < bounty_count(); id++) {
            const BountyDef *d = bounty_def(id);
            if (!d || d->region != r) continue;
            if (d->kind == BQ_HUNT) hunt++;
            else if (d->kind == BQ_ELITE) elite++;
            else if (d->kind == BQ_RELIC_GOLD || d->kind == BQ_RELIC_ALMAS || d->kind == BQ_RELIC_COL) relic++;
            else if (d->kind == BQ_SURV_KILLS || d->kind == BQ_SURV_VISIT) surv++;
            ck(d->title && d->title[0] && d->detail && d->detail[0], "title and detail");
            ck(d->cavern == r + 1, "cavern follows the region");
        }
        ck(hunt == 1 && elite == 1 && relic == 1 && surv == 1, "one of each kind per town");
    }
    ck(bounty_region_for_town(0) == 0 && bounty_region_for_town(1) == 0, "castle and Muralla share cave 1");
    ck(bounty_region_for_town(2) == 1 && bounty_region_for_town(3) == 2, "Satono, Bosque");
    ck(bounty_region_for_town(4) == 3 && bounty_region_for_town(5) == 4, "Helada, Tumba");
    ck(bounty_region_for_town(6) == 5 && bounty_region_for_town(7) == 6, "Dorado, Llama");
    ck(bounty_region_for_town(8) == 7 && bounty_region_for_town(9) == 7, "Pureza and Esco share cave 8");
    ck(bounty_region_for_town(10) == -1, "no tenth town");
    ck(bounty_region_for_cavern(1) == 0 && bounty_region_for_cavern(8) == 7, "caverns map onto regions");
    ck(!strcmp(bounty_region_name(0), "Muralla") && !strcmp(bounty_town_name(8), "Pureza"), "names");
    ck(bounty_def(bounty_find(0, BQ_ELITE))->arg == BOSS_CRAB, "Muralla elite is Cangrejo");
    ck(bounty_def(bounty_find(6, BQ_ELITE))->arg == BOSS_DRGN, "Llama elite is the Dragon");
    ck(bounty_def(bounty_find(7, BQ_ELITE))->arg == BOSS_AKMA, "Pureza elite is Alguien");
}

static void test_off(void)
{
    Bounty b;
    bounty_init(&b);
    int id = bounty_find(0, BQ_HUNT);
    ck(bounty_accept(&b, id) == -4, "accept does nothing while off");
    bounty_note_kill(&b, 1, 2);
    ck(bounty_progress(&b, id) == 0, "kills are ignored while off");
    uint8_t rgb[8 * 8 * 3];
    memset(rgb, 9, sizeof rgb);
    BountyView v;
    memset(&v, 0, sizeof v);
    v.b = &b;
    v.board = 1;
    v.toast = 1;
    v.hint = 1;
    v.scale = 1;
    ck(bounty_paint(rgb, 8, 8, &v) == rgb, "paint is a no-op while off");
    bounty_bind(&b);
    bounty_hook_kill(1, 2);
    ck(bounty_progress(&b, id) == 0, "the engine hook is a no-op while off");
    ck(!bounty_hook_might(), "no blessing while off");
    bounty_bind(NULL);
}

static void test_hunt_and_slots(void)
{
    Bounty b;
    enable(&b);
    int frog = bounty_find(0, BQ_HUNT);
    int slime = bounty_find(1, BQ_HUNT);
    int any = bounty_find(2, BQ_HUNT);
    int shell = bounty_find(3, BQ_HUNT);
    ck(bounty_accept(&b, frog) == 0, "accept the frog hunt");
    ck(bounty_accept(&b, slime) == 0 && bounty_accept(&b, any) == 0, "two more fit");
    ck(bounty_active_count(&b) == 3, "three active");
    ck(bounty_accept(&b, shell) == -1, "a fourth is refused");
    bounty_note_kill(&b, 1, 0);
    ck(bounty_progress(&b, frog) == 0, "a bat is not a frog");
    bounty_note_kill(&b, 2, 2);
    ck(bounty_progress(&b, frog) == 0, "cavern 2 does not advance cavern 1");
    for (int i = 0; i < 5; i++) bounty_note_kill(&b, 1, 2);
    ck(bounty_progress(&b, frog) == 5 && bounty_state(&b, frog) == BQ_ACTIVE, "five frogs");
    ck(strstr(bounty_toast(&b), "Frog hunt") != NULL, "a toast names the hunt");
    bounty_note_kill(&b, 1, 2);
    ck(bounty_state(&b, frog) == BQ_READY, "the sixth frog completes it");
    ck(strstr(bounty_toast(&b), "Complete") != NULL, "completion toast");
    for (int i = 0; i < 3; i++) bounty_note_kill(&b, 3, i);
    ck(bounty_progress(&b, any) == 3, "any class counts for a quarry");
    Game g;
    memset(&g, 0, sizeof g);
    ck(bounty_turn_in(&b, frog, &g) == 0, "turn in");
    ck(bounty_state(&b, frog) == BQ_DONE, "turned in");
    ck(g.gold == 150, "gold reward");
    ck(bounty_turn_in(&b, frog, &g) == -1, "cannot turn in twice");
    ck(bounty_accept(&b, shell) == 0, "a free slot accepts again");
}

static void test_elite_relic_survival(void)
{
    Bounty b;
    enable(&b);
    int elite = bounty_find(0, BQ_ELITE);
    int purse = bounty_find(0, BQ_RELIC_GOLD);
    int streak = bounty_find(0, BQ_SURV_KILLS);
    int visit = bounty_find(1, BQ_SURV_VISIT);
    int deep = bounty_find(1, BQ_RELIC_COL);
    int cache = bounty_find(2, BQ_RELIC_ALMAS);
    ck(bounty_accept(&b, elite) == 0, "accept Cangrejo");
    bounty_note_boss(&b, BOSS_TAKO);
    ck(bounty_state(&b, elite) == BQ_ACTIVE, "Pulpo is not Cangrejo");
    bounty_note_boss(&b, BOSS_CRAB);
    ck(bounty_state(&b, elite) == BQ_READY, "Cangrejo falls");

    ck(bounty_accept(&b, purse) == 0, "accept the purse");
    bounty_begin_run(&b, 1, 100, 0);
    bounty_note_run(&b, 1, 120, 0, 10);
    ck(bounty_progress(&b, purse) == 20 && bounty_state(&b, purse) == BQ_ACTIVE, "20 gold into the run");
    bounty_note_death(&b);
    ck(bounty_progress(&b, purse) == 0 && bounty_state(&b, purse) == BQ_ACTIVE, "death wipes an open relic");
    bounty_begin_run(&b, 1, 0, 0);
    bounty_note_run(&b, 1, 30, 0, 4);
    ck(bounty_state(&b, purse) == BQ_READY, "30 gold completes the purse");
    bounty_end_run(&b);
    ck(bounty_state(&b, purse) == BQ_READY, "leaving keeps a finished relic");

    ck(bounty_accept(&b, streak) == 0, "accept the streak");
    for (int i = 0; i < 3; i++) bounty_note_kill(&b, 1, 2);
    ck(bounty_progress(&b, streak) == 3, "streak counts the frogs too");
    bounty_note_death(&b);
    ck(bounty_progress(&b, streak) == 0, "death wipes the streak");
    ck(bounty_state(&b, elite) == BQ_READY, "a finished elite is not wiped");
    bounty_begin_run(&b, 1, 0, 0);
    for (int i = 0; i < 8; i++) bounty_note_kill(&b, 1, 3);
    ck(bounty_state(&b, streak) == BQ_READY, "eight kills finish the streak");

    ck(bounty_active_count(&b) == 3, "three slots held");
    Game g;
    memset(&g, 0, sizeof g);
    g.max_hp = 80;
    g.hp = 80;
    ck(bounty_turn_in(&b, purse, &g) == 0, "potion turn-in");
    ck(g.page[P_POTIONS] == 1, "potion lands in the first slot");
    ck(bounty_turn_in(&b, streak, &g) == 0, "might turn-in");
    ck(bounty_bless_kind(&b) == BQ_PAY_MIGHT && bounty_bless_left(&b) == 480, "might lasts 480 frames");
    bounty_bind(&b);
    ck(bounty_hook_might(), "the engine sees might");
    for (int i = 0; i < 479; i++) bounty_tick(&b);
    ck(bounty_hook_might(), "still up on the last frame");
    bounty_tick(&b);
    ck(!bounty_hook_might() && bounty_bless_kind(&b) == 0, "might expires");
    bounty_bind(NULL);

    enable(&b);
    ck(bounty_accept(&b, visit) == 0, "accept the walk");
    bounty_begin_run(&b, 2, 0, 0);
    ck(bounty_state(&b, visit) == BQ_READY, "entering the cavern explores it");
    ck(bounty_accept(&b, deep) == 0, "accept the column");
    bounty_begin_run(&b, 2, 0, 0);
    bounty_note_run(&b, 2, 0, 0, 39);
    ck(bounty_state(&b, deep) == BQ_ACTIVE, "column 39 is short");
    bounty_note_run(&b, 2, 0, 0, 40);
    ck(bounty_state(&b, deep) == BQ_READY, "column 40 finishes it");

    enable(&b);
    ck(bounty_accept(&b, cache) == 0, "accept the almas cache");
    bounty_begin_run(&b, 3, 0, 5);
    bounty_note_run(&b, 3, 0, 19, 0);
    ck(bounty_progress(&b, cache) == 14, "almas gained this run");
    bounty_end_run(&b);
    ck(bounty_progress(&b, cache) == 0 && bounty_state(&b, cache) == BQ_ACTIVE, "an unfinished relic resets on the way out");
}

static void test_observe_and_log(void)
{
    Bounty b;
    enable(&b);
    int elite = bounty_find(1, BQ_ELITE);
    ck(bounty_accept(&b, elite) == 0, "accept Pulpo");
    bounty_observe_cave(&b, 2, BOSS_TAKO, 1, 0, 0, 0, 0);
    ck(bounty_state(&b, elite) == BQ_READY, "the boss edge completes the elite");
    for (int i = 0; i < 80; i++) bounty_tick(&b);
    bounty_observe_cave(&b, 2, BOSS_TAKO, 1, 0, 0, 0, 0);
    ck(!bounty_toast(&b)[0], "the same boss does not toast again");

    uint8_t page[256];
    memset(page, 0, sizeof page);
    page[P_SAGES] = 0x80 | 0x01;
    page[0xA0] = 3;
    page[0x00] = 1;
    page[0x47] = 0xFF;
    BountyStory st;
    bounty_story(page, &st);
    ck(st.sages == 2 && strstr(st.sages_met, "Marid") && strstr(st.sages_met, "Indihar"), "sage bits");
    ck(st.tears == 3, "tears from the page");
    ck(st.bosses == 2 && strstr(st.bosses_down, "Cangrejo") && strstr(st.bosses_down, "Alguien"), "boss flags");

    bounty_set_open(&b, 1, 1, 1);
    char line[80];
    int id = -2, saw_story = 0, saw_pulpo = 0;
    int n = bounty_line_count(&b, page);
    ck(n > 8, "the board has a story and the contracts");
    for (int i = 0; i < n; i++) {
        ck(bounty_line(&b, page, i, line, sizeof line, &id), "line");
        if (strstr(line, "Sages 2/8") && strstr(line, "Tears 3/9") && strstr(line, "Bosses 2/9"))
            saw_story = 1;
        if (strstr(line, "Pulpo")) saw_pulpo = 1;
    }
    ck(saw_story, "story overview");
    ck(saw_pulpo, "the Satono board lists Pulpo");
    bounty_set_open(&b, 1, 0, 1);
    ck(bounty_cursor_use(&b, NULL) == -1, "a cave log does not turn in");
    ck(strstr(bounty_toast(&b), "town") != NULL, "it says to use a town board");
}

static void test_side_file(void)
{
    char dir[] = "/tmp/bountyXXXXXX";
    ck(mkdtemp(dir) != NULL, "temp dir");
    char ini[128];
    snprintf(ini, sizeof ini, "%s/zeliard.ini", dir);
    Bounty b;
    enable(&b);
    bounty_side_init(&b, ini);
    ck(b.enabled, "init keeps the switch");
    ck(strstr(bounty_side_path(&b), "zeliard-bounties.dat") != NULL, "side file name");
    ck(strstr(bounty_side_path(&b), "NAME.USR") == NULL, "not a NAME.USR");
    ck(strstr(bounty_side_path(&b), "rpg") == NULL, "not the rpg side file");
    int frog = bounty_find(0, BQ_HUNT);
    ck(bounty_accept(&b, frog) == 0, "accept before save");
    bounty_note_kill(&b, 1, 2);
    b.bless = BQ_PAY_REGEN;
    b.bless_left = 40;
    ck(bounty_side_save(&b) == 0, "save");
    Bounty c;
    bounty_init(&c);
    bounty_set_enabled(&c, 1);
    bounty_side_init(&c, ini);
    ck(bounty_side_load(&c) == 0, "load");
    ck(bounty_state(&c, frog) == BQ_ACTIVE && bounty_progress(&c, frog) == 1, "progress round-trips");
    ck(bounty_active_count(&c) == 1, "the slot round-trips");
    ck(bounty_bless_kind(&c) == BQ_PAY_REGEN && bounty_bless_left(&c) == 40, "blessing round-trips");
    int pulses = 0;
    for (int i = 0; i < 40; i++) if (bounty_regen_due(&c)) pulses++;
    ck(pulses == 2 && bounty_bless_kind(&c) == 0, "regen pulses twice then ends");

    FILE *bad = fopen(bounty_side_path(&c), "w");
    ck(bad != NULL, "rewrite");
    if (bad) { fputs("NOPE\n", bad); fclose(bad); }
    Bounty d;
    enable(&d);
    bounty_side_init(&d, ini);
    ck(bounty_side_load(&d) == 0 && bounty_state(&d, frog) == BQ_OFFERED, "a foreign file is left alone");
    remove(bounty_side_path(&c));
    rmdir(dir);
}

static void test_paint(void)
{
    int cx, cy, cw, ch, zx, zy, zw, zh;
    present_overlay_safe(320, 200, &cx, &cy, &cw, &ch);
    present_zoom_rect(320, 200, &zx, &zy, &zw, &zh);
    ck(cx == 48 && cy == 14 && cw == 224 && ch == 182, "320x200 crop");
    ck(cx == zx && cy == zy && cw == zw && ch == zh, "overlay rect is the zoom crop");
    present_overlay_safe(640, 400, &cx, &cy, &cw, &ch);
    ck(cx == 96 && cy == 28 && cw == 448 && ch == 364, "scaled crop");

    Bounty b;
    enable(&b);
    bounty_set_open(&b, 1, 1, 0);
    const int W = 320, H = 200;
    uint8_t *src = malloc((size_t)W * H * 3);
    uint8_t *keep = malloc((size_t)W * H * 3);
    ck(src && keep, "buffers");
    if (!src || !keep) return;
    for (int i = 0; i < W * H; i++) { src[i * 3] = 255; src[i * 3 + 1] = 0; src[i * 3 + 2] = 255; }
    memcpy(keep, src, (size_t)W * H * 3);
    BountyView v;
    memset(&v, 0, sizeof v);
    v.b = &b;
    v.board = 1;
    v.scale = 1;
    v.key_name = "B";
    uint8_t page[256];
    memset(page, 0, sizeof page);
    v.page = page;
    const uint8_t *out = bounty_paint(src, W, H, &v);
    ck(out != src, "the board copies the picture");
    present_overlay_safe(W, H, &cx, &cy, &cw, &ch);
    ck(!changed_outside(keep, out, W, H, cx, cy, cw, ch), "board stays inside the crop");
    ck(changed_inside(keep, out, W, cx, cy, cw, ch), "board paints inside the crop");

    b.open = 0;
    snprintf(b.toast, sizeof b.toast, "Frog hunt 1/6");
    b.toast_left = 10;
    v.board = 0;
    v.toast = 1;
    memcpy(src, keep, (size_t)W * H * 3);
    out = bounty_paint(src, W, H, &v);
    ck(out == src, "the toast is not a playfield banner");

    b.toast_left = 0;
    b.in_town = 1;
    v.toast = 0;
    v.hint = 1;
    memcpy(src, keep, (size_t)W * H * 3);
    out = bounty_paint(src, W, H, &v);
    ck(out == src, "the bounty prompt is not painted on the playfield");

    v.hint = 0;
    ck(bounty_paint(src, W, H, &v) == src, "nothing to draw returns the caller's buffer");
    {
        DashFlags f;
        DashPaint paint;
        DashLayout L;
        int ow = 0, oh = 0;
        memset(&f, 0, sizeof f);
        memset(&paint, 0, sizeof paint);
        f.scene = DASH_SCENE_OTHER;
        f.bounty = 1;
        ck(dash_compose(src, W, H, &f, &paint, &ow, &oh) == src, "intro hides the bounty prompt");
        f.scene = DASH_SCENE_TOWN;
        f.hud_exp = f.stamina = f.elemental = f.puzzle = 1;
        paint.prompt = "[B] Bounty Board";
        const uint8_t *band = dash_compose(src, W, H, &f, &paint, &ow, &oh);
        dash_layout(W, H, &f, &L);
        ck(band != src && dash_layout_clear(&L), "the prompt shares the dashboard without overlap");
        ck(band[(17 * W + 53) * 3] == 255 && band[(17 * W + 53) * 3 + 2] == 255,
           "the prompt does not cover the playfield");
        ck(band[(L.slot[DASH_PROMPT].y * W + L.slot[DASH_PROMPT].x + 4) * 3] != 255,
           "the prompt is drawn in its dashboard slot");
    }
    free(src);
    free(keep);
}

static void test_config(void)
{
    Config c;
    config_init(&c);
    ck(c.town_bounties == -1, "town_bounties defaults off");
    ck(config_set(&c, "town_bounties", "on") == 1 && c.town_bounties == 1, "on");
    char out[256];
    config_render(&c, out, sizeof out);
    ck(strstr(out, "town_bounties=on\n") != NULL, "written back");
    config_init(&c);
    ck(config_parse(&c, "town_bounties=off\nkey.bounty=F6\n") == 2, "off and the key");
    ck(c.town_bounties == 0, "off");
    ck(c.n_key == 1 && !strcmp(c.key[0].action, "bounty") && !strcmp(c.key[0].value, "F6"), "key.bounty");
    config_init(&c);
    ck(config_set(&c, "town_bounties", "maybe") == 0 && c.town_bounties == -1, "a bad value stays unset");
}

int main(void)
{
    test_catalogue();
    test_off();
    test_hunt_and_slots();
    test_elite_relic_survival();
    test_observe_and_log();
    test_side_file();
    test_paint();
    test_config();
    if (failed) {
        fprintf(stderr, "bounty: %d failed, %d passed\n", failed, passed);
        return 1;
    }
    printf("bounty: %d passed\n", passed);
    return 0;
}
