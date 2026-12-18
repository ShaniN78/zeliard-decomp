/* test_monsters_ext.c — tactical monsters, elemental statuses, remake difficulty.
 *
 * The summary line is "monsters ext: N passed, M failed" on purpose: make test
 * counts only lines that start with a number and the word "checks", and those
 * totals are quoted in the docs.  This binary is still part of `make test`.
 */
#include "monsters_ext.h"
#include "config.h"
#include "enemy.h"
#include "extra.h"
#include "hd.h"
#include "map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void world(void)
{
    memset(&ttiles, 0, sizeof ttiles);
    static const uint8_t pass[24] = {0, 1, 2, 8, 0x0B, 0x0C};
    memcpy(ttiles.lists, pass, 24);
    static char rows[MAP_ROWS][MAP_MAX_WIDTH + 1];
    static const char *ptr[MAP_ROWS];
    for (int r = 0; r < MAP_ROWS; r++) {
        memset(rows[r], r >= 13 ? '6' : '.', 96);
        rows[r][96] = 0;
        ptr[r] = rows[r];
    }
    map_from_text(&tmap, 96, ptr);
}

static void boot(void)
{
    monsters_ext_reset();
    game_init(&G, &tmap, &ttiles);
    game_place(&G, 20, 10, 0);
    G.nobj = 1;
    G.max_hp = 100;
    G.hp = 40;
    G.sword = 1;
    G.obj[0].col = 24;
    G.obj[0].row = 11;
    G.obj[0].home_col = 24;
    G.obj[0].home_row = 11;
    G.obj[0].type = 2;
    G.obj[0].hp = 10;
    uint8_t rc = 0xFF;
    if (!ai_map_col_to_ring(&G, G.obj[0].col, &rc)) G.obj[0].rcol = rc;
}

static void t_off_is_identity(void)
{
    boot();
    ck(!monsters_ext_monsters_on() && !monsters_ext_status_on() && !monsters_ext_remake_on(),
       "all three toggles default off");
    ck(monsters_ext_adjust_damage(&G, &G.obj[0], 4, 10) == 10, "damage is unchanged while off");
    ck(!monsters_ext_sword_blocked(&G, &G.obj[0]), "no shield block while off");
    ck(monsters_ext_before_ai(&G, &G.obj[0]) == 0, "original AI runs while off");
    ck(monsters_ext_scale_contact(&G, 10) == 10, "contact damage is unchanged while off");
    ck(monsters_ext_hero_incoming(&G, 7) == 7, "hero damage is unchanged while off");
    ck(!monsters_ext_hero_halt(&G), "the hero is not halted while off");
    G.boss.active = 1;
    G.boss.hp0 = 100;
    G.boss.hp = 100;
    monsters_ext_on_boss_init(&G);
    ck(G.boss.hp0 == 100 && G.boss.hp == 100, "boss HP is unchanged while off");
    static uint8_t rgb[8 * 8 * 3];
    memset(rgb, 0, sizeof rgb);
    const uint8_t *p = monsters_ext_paint(rgb, 8, 8, 1, &G, 0, 0, 8, 8);
    ck(p == rgb, "paint returns the caller's buffer while off");
    unsigned exp = G.exp, gold = (unsigned)G.gold, almas = G.almas;
    monsters_ext_set_role(0, MX_ARCH_SLIME, 1, MX_ELEM_FIRE);
    monsters_ext_on_death(&G, &G.obj[0]);
    ck(G.exp == exp && G.gold == gold && G.almas == almas, "a death adds nothing while monsters are off");
}

static void t_config(void)
{
    Config c;
    config_init(&c);
    char out[1024];
    config_render(&c, out, sizeof out);
    ck(strstr(out, "extra_monsters") == NULL && strstr(out, "elemental_status") == NULL
       && strstr(out, "remake_difficulty") == NULL, "unset toggles are omitted from the ini");
    ck(c.extra_monsters == -1 && c.elemental_status == -1 && c.remake_difficulty == -1,
       "unset means off, not on");
    ck(config_set(&c, "extra_monsters", "on") && c.extra_monsters == 1, "extra_monsters=on");
    ck(config_set(&c, "elemental_status", "off") && c.elemental_status == 0, "elemental_status=off");
    ck(config_set(&c, "remake_difficulty", "yes") && c.remake_difficulty == 1, "remake_difficulty=yes");
    ck(!config_set(&c, "extra_monsters", "maybe") && c.extra_monsters == 1, "a bad value is rejected");
    config_render(&c, out, sizeof out);
    ck(strstr(out, "extra_monsters=on\n") && strstr(out, "elemental_status=off\n")
       && strstr(out, "remake_difficulty=on\n"), "set toggles round-trip as on/off");
    Config d;
    config_init(&d);
    int n = config_parse(&d, "extra_monsters=on\nelemental_status=1\nremake_difficulty=0\nnope=on\n");
    ck(n == 3 && d.extra_monsters == 1 && d.elemental_status == 1 && d.remake_difficulty == 0,
       "the three keys parse and an unknown key does not");
}

static void t_shield(void)
{
    boot();
    monsters_ext_set_monsters(1);
    monsters_ext_set_role(0, MX_ARCH_SHIELD, 0, MX_ELEM_NONE);
    G.obj[0].rcol = (uint8_t)hero_rcol(&G);
    G.obj[0].hit = 0;                         /* facing left, nose to nose with a right-facing hero */
    G.attack_type = 0;
    ck(monsters_ext_sword_blocked(&G, &G.obj[0]), "a frontal slash is blocked");
    G.obj[0].hit = FACING_RIGHT;              /* looking away */
    ck(!monsters_ext_sword_blocked(&G, &G.obj[0]), "a slash from behind connects");
    G.obj[0].hit = 0;
    G.attack_type = 2;
    ck(!monsters_ext_sword_blocked(&G, &G.obj[0]), "a down-thrust plunges through the guard");
    G.attack_type = 1;
    ck(!monsters_ext_sword_blocked(&G, &G.obj[0]), "an upward slash is not a frontal block");
    G.attack_type = 0;
    G.obj[0].rcol = (uint8_t)(hero_rcol(&G) + 3);
    G.obj[0].hit = FACING_RIGHT;
    ck(!monsters_ext_sword_blocked(&G, &G.obj[0]), "a hero who got behind a right-facing guard connects");
    G.obj[0].hit = 0;
    ck(monsters_ext_sword_blocked(&G, &G.obj[0]), "the same guard facing the hero still blocks");

    G.attacking = 0xFF;
    G.attack_var = 1;
    G.attack_type = 0;
    G.obj[0].rcol = (uint8_t)hero_rcol(&G);
    G.obj[0].hit = 0;
    int cell = game_ring_add(&G, game_hero_cell(&G), 1);
    G.ring[cell] = 0x80;
    sword_apply(&G);
    ck(!(G.obj[0].hit & 0x40), "sword_apply does not land a blocked frontal slash");

    G.obj[0].hit = (uint8_t)(0x20 | 4);       /* Fuego, already the stun bit the AI will see */
    G.obj[0].hp = 10;
    enemy_take_damage(&G, &G.obj[0]);
    ck(G.obj[0].hp < 10, "magic still hurts a shielded guard");
}

static void t_elements(void)
{
    boot();
    monsters_ext_set_status(1);
    tmap.cavern = 4;                          /* ice cave: weak fire, resist ice/water */
    remove("/tmp/zeliard-bestiary.dat");
    monsters_ext_bind_side("/tmp/zeliard.ini");
    unsigned fire = monsters_ext_adjust_damage(&G, &G.obj[0], 4, 10);
    unsigned water = monsters_ext_adjust_damage(&G, &G.obj[0], 7, 10);
    ck(fire == 20, "an ice-cave foe takes double from Fuego");
    ck(water == 5, "an ice-cave foe resists Agua");
    ck(monsters_ext_known(4, 2, MX_ELEM_FIRE, 1), "the fire weakness is recorded");
    ck(monsters_ext_known(4, 2, MX_ELEM_WATER, 0), "the water resistance is recorded");
    ck(!monsters_ext_known(4, 2, MX_ELEM_LIGHTNING, 1), "an untested element stays unknown");

    tmap.cavern = 7;                          /* heat: weak ice/water, resist fire */
    ck(monsters_ext_adjust_damage(&G, &G.obj[0], 7, 8) == 16, "a fire-cave foe is weak to water");
    ck(monsters_ext_adjust_damage(&G, &G.obj[0], 4, 8) == 4, "a fire-cave foe resists fire");

    tmap.cavern = 2;
    monsters_ext_set_role(0, MX_ARCH_SHIELD, 0, MX_ELEM_NONE);
    ck(monsters_ext_adjust_damage(&G, &G.obj[0], 3, 10) == 20, "an armored guard is weak to Saeta");

    G.sword = 9;                              /* Dawn Brand */
    tmap.cavern = 4;
    ck(monsters_ext_adjust_damage(&G, &G.obj[0], 1, 10) == 20, "Dawn Brand counts as fire");
    G.sword = 8;                              /* Tempest */
    tmap.cavern = 8;
    ck(monsters_ext_adjust_damage(&G, &G.obj[0], 1, 10) == 20, "Tempest Sword counts as lightning");

    monsters_ext_set_status_timer(0, MX_ST_SHOCK, 6);
    tmap.cavern = 1;
    G.sword = 1;
    /* cavern 1 is already weak to lightning; use a physical hit so only shock applies */
    unsigned shocked = monsters_ext_adjust_damage(&G, &G.obj[0], 1, 10);
    ck(shocked == 15, "shock adds half again to the hit");
}

static void t_status_timers(void)
{
    boot();
    monsters_ext_set_status(1);
    monsters_ext_set_status_timer(0, MX_ST_BURN, 9);
    G.obj[0].hp = 10;
    monsters_ext_before_ai(&G, &G.obj[0]);
    ck(G.obj[0].hp == 8, "burn ticks for 2 on its interval");
    ck(monsters_ext_status_timer(0, MX_ST_BURN) == 8, "the burn timer counts down");

    monsters_ext_set_hero_status(MX_ST_POISON, 13);
    G.hp = 50;
    monsters_ext_frame(&G);
    ck(G.hp == 48, "poison on Garland ticks for 2");
    ck(monsters_ext_hero_status(MX_ST_POISON) == 12, "the poison timer counts down");
    monsters_ext_on_potion(&G, 0);
    ck(monsters_ext_hero_status(MX_ST_POISON) == 0, "Ken'ko Potion is the antidote");
    monsters_ext_set_hero_status(MX_ST_POISON, 20);
    monsters_ext_set_hero_status(MX_ST_BURN, 10);
    monsters_ext_on_potion(&G, 1);
    ck(monsters_ext_hero_status(MX_ST_POISON) == 0 && monsters_ext_hero_status(MX_ST_BURN) == 10,
       "Juu-en clears poison and leaves burn");
    monsters_ext_on_heal(&G);
    ck(monsters_ext_hero_status(MX_ST_BURN) == 0, "Cura clears the remaining statuses");

    monsters_ext_set_hero_status(MX_ST_SHOCK, 4);
    G.frame_no = 3;
    ck(monsters_ext_hero_halt(&G), "shock stuns the hero");
    monsters_ext_set_hero_status(MX_ST_SHOCK, 0);
    monsters_ext_set_hero_status(MX_ST_FREEZE, 4);
    G.frame_no = 1;
    ck(monsters_ext_hero_halt(&G), "freeze skips every other hero frame");
    G.frame_no = 2;
    ck(!monsters_ext_hero_halt(&G), "freeze lets the other frame through");

    monsters_ext_arm_bolt(monsters_ext_bolt_tag(MX_ELEM_POISON));
    monsters_ext_set_hero_status(MX_ST_SHOCK, 4);
    unsigned d = monsters_ext_hero_incoming(&G, 8);
    ck(d == 12, "a shocked hero takes extra damage from the bolt");
    ck(monsters_ext_hero_status(MX_ST_POISON) > 0, "the bolt's element is applied");
    ck(monsters_ext_hero_incoming(&G, 8) == 12, "the bolt tag is consumed");
}

static void t_split_and_elite(void)
{
    boot();
    monsters_ext_set_monsters(1);
    G.nobj = 3;
    G.obj[1].home_col = 0xFFFF;
    G.obj[1].col = 0xFFFF;
    G.obj[1].row = 0;
    G.obj[2].home_col = 0xFFFF;
    G.obj[2].col = 0xFFFF;
    G.obj[2].row = 0;
    monsters_ext_set_role(0, MX_ARCH_SLIME, 0, MX_ELEM_FIRE);
    G.obj[0].type = 2;
    monsters_ext_on_death(&G, &G.obj[0]);
    int kids = 0, fast = 0;
    for (int i = 1; i < 3; i++) {
        if (G.obj[i].home_col == 0xFFFF) continue;
        kids++;
        if (G.obj[i].hp > 0 && G.obj[i].hp < 10) fast++;
        ck(monsters_ext_state(i) == 0, "a child starts in the walk state");
    }
    ck(kids == 2, "a slime splits into two children");
    ck(fast == 2, "the children are smaller");

    boot();
    monsters_ext_set_monsters(1);
    monsters_ext_set_role(0, MX_ARCH_NONE, 1, MX_ELEM_FIRE);
    G.obj[0].hp = 10;
    G.exp = 0;
    G.gold = 0;
    G.almas = 0;
    monsters_ext_after_ai(&G, &G.obj[0]);
    ck(G.obj[0].hp == 20, "an elite's HP is doubled on its first live frame");
    monsters_ext_set_remake(1);
    monsters_ext_set_role(0, MX_ARCH_NONE, 1, MX_ELEM_FIRE);
    G.obj[0].hp = 10;
    monsters_ext_after_ai(&G, &G.obj[0]);
    ck(G.obj[0].hp == 30, "remake difficulty triples an elite's HP");
    G.obj[0].type = 2;
    monsters_ext_on_death(&G, &G.obj[0]);
    ck(G.exp == 60 && G.gold == 30 && G.almas == 20, "an elite pays bonus EXP, gold and almas");
}

static void t_movers(void)
{
    boot();
    monsters_ext_set_monsters(1);
    monsters_ext_set_role(0, MX_ARCH_CASTER, 0, MX_ELEM_FIRE);
    G.frame_no = 32;
    shots_clear(&G);
    int handled = monsters_ext_before_ai(&G, &G.obj[0]);
    ck(handled == 1 && monsters_ext_state(0) == 1, "a caster telegraphs before it shoots");
    for (int i = 0; i < 6; i++) monsters_ext_before_ai(&G, &G.obj[0]);
    ck(G.shots[0].col != 0 && G.shots[0].col != 0xFF, "the bolt leaves the caster");
    ck(G.shots[0].script == monsters_ext_bolt_tag(MX_ELEM_FIRE), "the bolt carries the fire tag");

    boot();
    monsters_ext_set_monsters(1);
    monsters_ext_set_role(0, MX_ARCH_CHARGER, 0, MX_ELEM_NONE);
    int saw = 0;
    for (int i = 0; i < 30 && !saw; i++) {
        G.frame_no = (unsigned)i;
        monsters_ext_before_ai(&G, &G.obj[0]);
        if (monsters_ext_state(0) != 0) saw = 1;
    }
    ck(saw, "a charger leaves its walk and telegraphs a dash");

    boot();
    monsters_ext_set_monsters(1);
    monsters_ext_set_status(1);
    monsters_ext_set_status_timer(0, MX_ST_FREEZE, 5);
    uint16_t col = G.obj[0].col;
    int skip = monsters_ext_before_ai(&G, &G.obj[0]);
    ck(skip == 1 && G.obj[0].col == col, "a frozen foe skips its attack on the odd tick");
    monsters_ext_set_status_timer(0, MX_ST_SHOCK, 3);
    ck(monsters_ext_before_ai(&G, &G.obj[0]) == 1, "shock interrupts the foe");
    ck(monsters_ext_status_timer(0, MX_ST_SHOCK) == 2, "the stun counts down");
}

static void t_roll_and_remake(void)
{
    boot();
    monsters_ext_set_monsters(1);
    int a1 = -1, e1 = -1, a2 = -1, e2 = -1;
    ck(monsters_ext_roll(&G, 0, &a1, &e1) == 1, "a live foe can be rolled");
    monsters_ext_roll(&G, 0, &a2, &e2);
    ck(a1 == a2 && e1 == e2, "the archetype roll is deterministic");
    ck(a1 >= MX_ARCH_NONE && a1 <= MX_ARCH_SLIME, "the roll stays inside the archetype set");
    tmap.cavern = 4;
    G.obj[0].type = 2;                        /* icicle */
    int ai = 9, ei = 9;
    ck(monsters_ext_roll(&G, 0, &ai, &ei) == 0 && ai == 0 && ei == 0, "an icicle is not upgraded");
    ck(monsters_ext_elite_rate() == 12, "elite rate is 12 without remake difficulty");
    monsters_ext_set_remake(1);
    ck(monsters_ext_elite_rate() == 28, "remake difficulty raises the elite rate");

    G.boss.active = 1;
    G.boss.index = 13;                        /* dragon, resists fire, weak to ice */
    G.boss.hp0 = 100;
    G.boss.hp = 100;
    monsters_ext_on_boss_init(&G);
    ck(G.boss.hp0 == 150 && G.boss.hp == 150, "remake difficulty raises boss HP by half");
    G.boss.hp = 70;
    ck(monsters_ext_boss_phase(&G) == 2, "phase 2 begins under half HP");
    G.boss.hp = 30;
    ck(monsters_ext_boss_phase(&G) == 3, "phase 3 begins under a quarter HP");
    monsters_ext_set_status(1);
    monsters_ext_note_source(4);              /* Fuego */
    ck(monsters_ext_boss_damage(&G, 10) == 5, "the dragon resists fire");
    monsters_ext_note_source(7);              /* Agua */
    ck(monsters_ext_boss_damage(&G, 10) == 20, "the dragon is weak to water");

    G.boss.hp = 150;
    G.boss.col = 24;
    G.boss.row = 11;
    G.frame_no = 80;
    G.boss_dying = 0;
    G.boss_cutscene = 0;
    shots_clear(&G);
    monsters_ext_boss_tick(&G);
    ck(G.shots[0].col != 0 && G.shots[0].col != 0xFF, "a remake boss fires a phase bolt on its cadence");
    ck(monsters_ext_scale_contact(&G, 10) == 15, "remake difficulty scales contact damage");
}

static void t_paint_and_hd(void)
{
    boot();
    monsters_ext_set_monsters(1);
    monsters_ext_set_role(0, MX_ARCH_SHIELD, 1, MX_ELEM_ICE);
    G.obj[0].rcol = 10;
    G.obj[0].row = G.scroll_row;
    enum { W = 320, H = 200 };
    uint8_t *rgb = (uint8_t *)calloc((size_t)W * H * 3, 1);
    ck(rgb != NULL, "paint buffer allocated");
    if (!rgb) return;
    const uint8_t *p = monsters_ext_paint(rgb, W, H, 1, &G, 48, 14, 224, 182);
    ck(p != rgb, "an elite guard adds pixels");
    int border = rgb[2 * W * 3 + 2 * 3] | rgb[2 * W * 3 + 2 * 3 + 1] | rgb[2 * W * 3 + 2 * 3 + 2];
    ck(border == 0, "the stone-frame corner is left alone");
    int inside = 0;
    if (p) {
        for (int y = 14; y < 40 && !inside; y++)
            for (int x = 48; x < 160; x++) {
                const uint8_t *q = p + ((size_t)y * W + (size_t)x) * 3;
                if (q[0] | q[1] | q[2]) { inside = 1; break; }
            }
    }
    ck(inside, "the outline sits inside the zoom crop");
    free(rgb);

    hd_reset();
    uint8_t rgba[16 * 16 * 4];
    memset(rgba, 255, sizeof rgba);
    hd_add_rgba(HD_EXTRA, MX_HD_ARCH, MX_ARCH_SHIELD, rgba, 16, 16, 16);
    ck(hd_loaded(HD_EXTRA, MX_HD_ARCH, MX_ARCH_SHIELD), "a monster archetype PNG registers");
    ck(!hd_loaded(HD_EXTRA, MX_HD_BOLT, MX_ELEM_FIRE), "a missing bolt PNG does not register");
    hd_reset();
}

int main(void)
{
    world();
    t_off_is_identity();
    t_config();
    t_shield();
    t_elements();
    t_status_timers();
    t_split_and_elite();
    t_movers();
    t_roll_and_remake();
    t_paint_and_hd();
    fprintf(stdout, "monsters ext: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
