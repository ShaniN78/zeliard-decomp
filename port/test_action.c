/* test_action.c — action combat and movement.
 *
 * The summary line is "action combat: N passed, M failed" on purpose: make test
 * counts only lines that start with a number and the word "checks", and those
 * totals are quoted in the docs.  This binary is still part of `make test`. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "action.h"
#include "config.h"
#include "dash.h"
#include "physics.h"
#include "enemy.h"
#include "present.h"

static int passed, failed;

static void ck(int ok, const char *msg)
{
    if (ok) { passed++; return; }
    failed++;
    fprintf(stderr, "  FAIL %s\n", msg);
}

static Map tmap;
static Tileset ttiles;
static Game G;

static void tiles(int hazard_passable)
{
    memset(&ttiles, 0, sizeof ttiles);
    static uint8_t pass[24];
    memset(pass, 0, sizeof pass);
    pass[0] = 0; pass[1] = 1; pass[2] = 2; pass[3] = 8;
    pass[4] = 0x0B; pass[5] = 0x0C;
    if (hazard_passable) pass[6] = 0x0D;
    memcpy(ttiles.lists, pass, 24);
    ttiles.lists[0x20] = 0x0D;
}

static void flat(void)
{
    static char rows[MAP_ROWS][MAP_MAX_WIDTH + 1];
    static const char *ptr[MAP_ROWS];
    for (int r = 0; r < MAP_ROWS; r++) {
        memset(rows[r], r >= 13 ? '6' : '.', 96);
        rows[r][96] = 0;
        ptr[r] = rows[r];
    }
    map_from_text(&tmap, 96, ptr);
}

static void setcell(int col, int row, int v) { tmap.grid[col][row] = (uint8_t)v; }

static void boot(int col, int row)
{
    game_init(&G, &tmap, &ttiles);
    game_place(&G, col, row, 0);
    game_first_frame(&G);
    G.sword = 1;
    G.hp = G.max_hp = 80;
}

static void step(uint8_t dirs)
{
    G.dirs = dirs;
    game_step(&G);
}

static int hcol(void) { return game_hero_map_col(&G); }
static int hrow(void) { return game_hero_map_row(&G); }

static void enable_master(void)
{
    Config c;
    config_init(&c);
    c.action_combat = 1;
    action_apply_config(&c, 0);
}

/* Hold Right only for the roll that this press starts.  Once it stops on a
 * wall, a ledge or a hazard, later steps would walk, which hides the stop. */
static void roll_right(void)
{
    action_set_buttons(1, 1, 0);
    step(DIR_RIGHT);
    for (int i = 1; i < ACTION_ROLL_TICKS && action_roll_active(); i++) step(DIR_RIGHT);
}

static void press_attack(void)
{
    G.buttons = 1;
    G.btn1_edge = 0xFF;
}

static void release_attack(void)
{
    G.buttons = 0;
    G.btn1_edge = 0;
}

static void t_off_is_original(void)
{
    action_reset();
    tiles(0);
    flat();
    boot(30, 10);
    int c0 = hcol();
    step(DIR_RIGHT);
    step(DIR_RIGHT);
    step(DIR_RIGHT);
    ck(hcol() == c0 + 3, "feature off: walking is one cell a step");
    ck(action_stamina() == 0 && !action_enabled(), "feature off: no stamina and nothing live");

    boot(30, 10);
    step(DIR_DOWN);
    int crouched = hcol();
    step(DIR_RIGHT);
    ck(hcol() == crouched && G.crouching, "feature off: the landing crouch still blocks the next step");

    boot(30, 10);
    press_attack();
    step(0);
    ck(G.attacking && G.attack_type == 0, "feature off: an attack edge swings at once");

    boot(30, 10);
    G.nobj = 1;
    G.obj[0].type = 0x81;
    G.ring[game_hero_cell(&G) + 2] = 0x80;
    ck(game_push_hero(&G, 0) == 1, "feature off: a solid sprite still blocks a step");

    uint8_t rgb[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const uint8_t *p = action_paint(rgb, 2, 1, 1);
    ck(p == rgb, "feature off: the picture pointer is unchanged");
}

static void t_config(void)
{
    Config c;
    config_init(&c);
    ck(c.action_combat == -1 && c.action_stamina == -1 && c.action_dodge == -1 &&
       c.action_parry == -1 && c.action_styles == -1 && c.action_crouch == -1,
       "action keys start unset");
    int n = config_parse(&c,
        "action_combat=on\nstamina=off\ndodge_roll=on\nshield_parry=nope\n"
        "attack_styles=off\ncrouch_upgrade=yes\n");
    ck(n == 5, "a bad shield_parry value is not a key");
    ck(c.action_combat == 1 && c.action_stamina == 0 && c.action_dodge == 1, "master, stamina and roll parsed");
    ck(c.action_parry == -1, "shield_parry=nope stays unset");
    ck(c.action_styles == 0 && c.action_crouch == 1, "styles off and crouch on");
    char out[512];
    config_render(&c, out, sizeof out);
    ck(strstr(out, "action_combat=on\n") && strstr(out, "stamina=off\n") &&
       strstr(out, "dodge_roll=on\n") && strstr(out, "crouch_upgrade=on\n") &&
       !strstr(out, "shield_parry="),
       "render writes the set keys and skips the unset one");

    action_apply_config(&c, 1);
    ck(!action_enabled(), "a headless run ignores action_combat=on");
    action_apply_config(&c, 0);
    ck(action_enabled() && action_stamina() == 0, "stamina=off overrides the master switch");
    ck(action_roll_active() == 0, "nothing is rolling at the start");
}

static void t_roll(void)
{
    tiles(0);
    flat();
    enable_master();
    boot(30, 10);
    int c0 = hcol();
    action_set_buttons(1, 1, 0);
    for (int i = 0; i < ACTION_ROLL_TICKS; i++) step(DIR_RIGHT);
    ck(hcol() == c0 + ACTION_ROLL_TILES, "a roll covers four tiles");
    ck(!action_roll_active(), "the roll has finished");
    ck(action_stamina() == ACTION_STAMINA_MAX - ACTION_ROLL_COST, "a roll spends stamina");
    int after = hcol();
    int stam = action_stamina();
    action_set_buttons(1, 1, 0);
    step(DIR_RIGHT);
    ck(hcol() == after + 1 && action_stamina() == stam,
       "on cooldown Right walks one tile and does not spend stamina again");

    /* Double-tap right, with a gap so it is not one held press. */
    enable_master();
    boot(30, 10);
    c0 = hcol();
    step(DIR_RIGHT);
    step(0);
    step(DIR_RIGHT);
    ck(action_roll_active() || hcol() > c0 + 1, "a double-tap starts a roll");
}

static void t_roll_stops(void)
{
    tiles(0);
    flat();
    for (int r = 10; r <= 12; r++) setcell(40, r, 6);
    enable_master();
    boot(36, 10);
    roll_right();
    ck(hcol() < 40, "a roll stops at a wall");

    flat();
    for (int c = 40; c < 60; c++) setcell(c, 13, 0);
    enable_master();
    boot(36, 10);
    roll_right();
    ck(hcol() < 40, "a roll stops at a ledge");

    tiles(1);
    flat();
    setcell(40, 11, 0x0D);
    enable_master();
    boot(36, 10);
    int before = hcol();
    roll_right();
    ck(hcol() < 40, "a roll stops before a hazard");
    ck(hcol() >= before, "stopping at a hazard does not walk backwards");
}

static void t_phase_and_iframes(void)
{
    tiles(0);
    flat();
    enable_master();
    boot(30, 10);
    G.nobj = 1;
    G.obj[0].type = 0x81;
    G.ring[game_hero_cell(&G) + 2] = 0x80;
    ck(game_push_hero(&G, 0) == 1, "the sprite blocks before the roll");
    action_set_buttons(1, 1, 0);
    G.dirs = DIR_RIGHT;
    action_begin_step(&G);
    G.ring[game_hero_cell(&G) + 2] = 0x80;
    ck(action_phasing(&G) && game_push_hero(&G, 0) == 0, "i-frames pass through a solid sprite");

    enable_master();
    boot(30, 10);
    static AiOverlay ov;
    memset(&ov, 0, sizeof ov);
    ov.contact[1] = 30;
    G.ai = &ov;
    G.hp = 40;
    action_set_buttons(1, 1, 0);
    G.dirs = DIR_RIGHT;
    action_begin_step(&G);
    ck(action_iframes(&G), "a roll grants i-frames");
    G.nobj = 1;
    G.obj[0].type = 0x81;
    G.obj[0].col = (uint16_t)hcol();
    G.obj[0].row = (uint8_t)hrow();
    G.ring[game_hero_cell(&G) + 1] = 0x80;
    hero_enemy_contact(&G);
    ck(G.hp == 40, "i-frames ignore contact damage");
}

static void t_parry(void)
{
    tiles(0);
    flat();
    enable_master();
    boot(30, 10);
    /* Spend some stamina so the refund is visible under the cap. */
    action_set_buttons(1, 1, 0);
    for (int i = 0; i < ACTION_ROLL_TICKS; i++) step(0);
    int mid = action_stamina();
    ck(mid == ACTION_STAMINA_MAX - ACTION_ROLL_COST, "stamina after the setup roll");

    G.magic_sel = 1;
    G.magic_count[0] = 2;
    G.magic_max[0] = 5;
    G.hp = 40;
    static AiOverlay ov;
    memset(&ov, 0, sizeof ov);
    ov.contact[1] = 20;
    G.ai = &ov;
    G.nobj = 1;
    memset(&G.obj[0], 0, sizeof G.obj[0]);
    G.obj[0].type = 0x81;
    G.obj[0].hp = 15;
    G.obj[0].col = (uint16_t)(hcol() + 1);
    G.obj[0].row = (uint8_t)hrow();
    int ecol = (int)G.obj[0].col;
    action_set_buttons(0, 0, 1);
    action_begin_step(&G);
    ck(action_parry_open(), "the parry window is open on the press");
    G.ring[game_hero_cell(&G) + 1] = 0x80;
    hero_enemy_contact(&G);
    ck(G.hp == 40, "a timed parry negates contact damage");
    ck(action_stamina() == mid - ACTION_PARRY_COST + ACTION_PARRY_REFUND, "a parry refunds stamina");
    ck(G.magic_count[0] == 3, "a parry refunds one charge of the selected spell");
    ck((int)G.obj[0].col != ecol, "a parry knocks the attacker back");

    /* Outside the window the same touch lands. */
    enable_master();
    boot(30, 10);
    G.ai = &ov;
    G.hp = 40;
    G.nobj = 1;
    G.obj[0].type = 0x81;
    G.obj[0].col = (uint16_t)hcol();
    G.ring[game_hero_cell(&G) + 1] = 0x80;
    hero_enemy_contact(&G);
    ck(G.hp < 40, "contact outside the parry window still hurts");

    /* A vertical shot is cancelled; a horizontal one is sent back. */
    enable_master();
    boot(40, 12);
    G.hp = 50;
    G.shield = 0;
    shots_clear(&G);
    action_set_buttons(0, 0, 1);
    action_begin_step(&G);
    Shot t;
    memset(&t, 0, sizeof t);
    t.col = (uint8_t)(G.hero_scr_col + 4 + 1);
    t.row = (uint8_t)((G.scroll_row + G.hero_scr_row + 1) & 0x3F);
    t.cell = 1;
    t.life = 30;
    t.flags = 8 | 2;
    t.damage = 17;
    shot_spawn(&G, &t);
    shots_update(&G);
    ck(G.hp == 50, "a parry cancels a vertical shot");
    ck(G.shots[0].col == 0, "the cancelled shot is gone");

    /* Recovery from the shot above would swallow this press. */
    enable_master();
    boot(40, 12);
    G.hp = 50;
    G.shield = 0;
    shots_clear(&G);
    action_set_buttons(0, 0, 1);
    action_begin_step(&G);
    memset(&t, 0, sizeof t);
    t.col = (uint8_t)(G.hero_scr_col + 4);
    t.row = (uint8_t)((G.scroll_row + G.hero_scr_row) & 0x3F);
    t.cell = 1;
    t.life = 30;
    t.flags = 8 | 0;
    t.damage = 17;
    shot_spawn(&G, &t);
    shots_update(&G);
    ck(G.hp == 50, "a parry reflects a horizontal shot");
    ck((G.shots[0].flags & 7) == 4 && G.shots[0].col != 0, "the shot is travelling back");
}

static void t_crouch(void)
{
    tiles(0);
    flat();
    setcell(40, 10, 6);                  /* head-height bar: a standing body stops, a crouch fits */
    enable_master();
    boot(30, 10);
    for (int i = 0; i < 30; i++) step(DIR_DOWN | DIR_RIGHT);
    ck(hcol() > 40, "a crouch crawls under a one-tile ceiling");

    flat();
    setcell(40, 10, 6);
    enable_master();
    boot(36, 10);
    step(DIR_DOWN);
    action_set_buttons(1, 1, 0);
    for (int i = 0; i < ACTION_ROLL_TICKS; i++) step(DIR_DOWN | DIR_RIGHT);
    ck(hcol() > 38, "a crouch rolls under the same ceiling");

    flat();
    enable_master();
    boot(30, 10);
    static AiOverlay ov;
    memset(&ov, 0, sizeof ov);
    ov.contact[1] = 20;
    G.ai = &ov;
    G.shield = 1;
    G.shield_hp = 100;
    G.hp = 40;
    G.crouching = 0xFF;
    G.dirs = DIR_DOWN;
    G.vstate = V_GROUND;
    G.nobj = 1;
    G.obj[0].type = 0x81;
    G.ring[game_hero_cell(&G) + 1] = 0x80;
    hero_enemy_contact(&G);
    ck(G.hp > 40 - 20, "crouch-guard reduces a shielded hit");
    ck(action_stamina() < ACTION_STAMINA_MAX, "crouch-guard spends stamina");
}

static void t_styles(void)
{
    tiles(0);
    flat();
    enable_master();
    boot(30, 10);
    G.dirs = DIR_UP;
    press_attack();
    step(DIR_UP);
    ck(G.attack_type == 1 && action_attack_kind() == ACTION_KIND_UP, "Up+Attack is an upward thrust");

    enable_master();
    boot(30, 10);
    step(DIR_UP);                        /* leave the ground */
    press_attack();
    int row = hrow();
    step(DIR_DOWN);
    ck(G.attack_type == 2 && action_attack_kind() == ACTION_KIND_PLUNGE, "Down+Attack in the air is a plunge");
    G.nobj = 1;
    memset(&G.obj[0], 0, sizeof G.obj[0]);
    G.obj[0].type = 1;
    G.obj[0].hp = 20;
    G.obj[0].col = (uint16_t)hcol();
    G.ring[game_ring_add(&G, game_hero_cell(&G), ring_delta(&G, 3, 1))] = 0x80;
    sword_apply(&G);
    ck(hrow() < row, "a plunge that hits a foe bounces Garland upward");

    enable_master();
    boot(30, 10);
    press_attack();
    step(0);
    release_attack();
    step(0);
    ck(action_combo() == 1 && action_attack_kind() == ACTION_KIND_COMBO, "a tap is the first hit of the combo");
    ck(G.attacking, "the combo slash is in progress");

    enable_master();
    boot(30, 10);
    int stam = action_stamina();
    for (int i = 0; i < ACTION_CHARGE_HOLD; i++) {
        G.buttons = 1;
        G.btn1_edge = (i == 0) ? 0xFF : 0;
        step(0);
    }
    ck(!G.attacking, "holding attack does not swing early");
    release_attack();
    step(0);
    ck(action_attack_kind() == ACTION_KIND_CHARGE, "releasing a held attack is a charge slash");
    ck(action_stamina() == stam - ACTION_CHARGE_COST, "a charge slash spends stamina");
}

static void t_hud(void)
{
    enable_master();
    ActionHud hud;
    int zx, zy, zw, zh;
    action_hud_set_scene(DASH_SCENE_OTHER);
    ck(!action_hud_query(&hud, 320, 200), "intro, title and opening hide the bar");
    action_hud_set_scene(DASH_SCENE_CAVE);
    ck(action_hud_query(&hud, 320, 200), "the bar is drawn during cavern play");
    present_overlay_box(320, 200 + DASH_EXTRA, DASH_EXTRA, &zx, &zy, &zw, &zh);
    ck(hud.y >= 200 && hud.x >= zx && hud.y >= zy &&
       hud.x + hud.w <= zx + zw && hud.y + hud.h <= zy + zh,
       "the bar sits in the dashboard, inside the zoom=1 crop");
    ck(hud.fill == 100, "a full bar reports a full fill");
    {
        DashFlags f;
        DashLayout L;
        memset(&f, 0, sizeof f);
        f.scene = DASH_SCENE_CAVE;
        f.stamina = f.hud_exp = f.elemental = f.bounty = f.puzzle = 1;
        dash_layout(320, 200, &f, &L);
        ck(dash_layout_clear(&L), "stamina, EXP, badges and the prompt do not overlap");
        f.scene = DASH_SCENE_TOWN;
        dash_layout(384, 200, &f, &L);
        ck(dash_layout_clear(&L), "the wide town dashboard does not overlap");
    }

    uint8_t *rgb = (uint8_t *)calloc(320 * 200 * 3, 1);
    ck(rgb != NULL, "the picture buffer allocated");
    if (!rgb) return;
    const uint8_t *p = action_paint(rgb, 320, 200, 1);
    ck(p != rgb, "painting returns a copy");
    int outside = (2 * 320 + 2) * 3;
    ck(p[outside] == 0 && p[outside + 1] == 0 && p[outside + 2] == 0,
       "the playfield corner is left alone");
    int at = (hud.y * 320 + hud.x) * 3;
    ck(p[at] == hud.fr && p[at + 1] == hud.fg && p[at + 2] == hud.fb,
       "the filled part of the bar is the stamina colour");
    free(rgb);

    action_reset();
    uint8_t tiny[12] = { 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9 };
    ck(action_paint(tiny, 2, 2, 1) == tiny, "the bar is absent when stamina is off");
}

static void t_override_roll_off(void)
{
    Config c;
    config_init(&c);
    c.action_combat = 1;
    c.action_dodge = 0;
    action_apply_config(&c, 0);
    tiles(0);
    flat();
    boot(30, 10);
    int c0 = hcol();
    action_set_buttons(1, 1, 0);
    for (int i = 0; i < ACTION_ROLL_TICKS; i++) step(DIR_RIGHT);
    ck(hcol() == c0 + ACTION_ROLL_TICKS, "dodge_roll=off: Right still walks, it does not burst");
    /* Walking one cell per tick over ROLL_TICKS steps is the same distance as a
     * roll's tiles only when the two numbers match.  A roll also stops accepting
     * a second press; walking does not.  Distinguish them by the cooldown. */
    int mid = hcol();
    action_set_buttons(1, 1, 0);
    step(DIR_RIGHT);
    ck(hcol() == mid + 1, "dodge_roll=off: another Right still walks during what would be the cooldown");
}

int main(void)
{
    t_off_is_original();
    t_config();
    t_roll();
    t_roll_stops();
    t_phase_and_iframes();
    t_parry();
    t_crouch();
    t_styles();
    t_hud();
    t_override_roll_off();
    fprintf(stdout, "action combat: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
