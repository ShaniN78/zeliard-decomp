/* test_extra.c — the extra spell and weapon catalogue.
 *
 * The summary line is "extra content: N passed, M failed" on purpose: make test
 * counts only lines that start with a number and the word "checks", and those
 * totals are quoted in the docs.  This binary is still part of `make test`. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "extra.h"
#include "config.h"
#include "physics.h"
#include "enemy.h"
#include "map.h"
#include "player.h"
#include "rpg.h"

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
    game_init(&G, &tmap, &ttiles);
    game_place(&G, 20, 10, 0);
    G.nobj = 0;
    G.max_hp = 100;
    G.hp = 40;
}

static void cast(int id)
{
    G.magic_sel = (uint8_t)id;
    G.attacking = 0;
    G.magic_active = 0;
    G.casting = 0;
    G.cast_timer = 0;
    G.btn2_edge = 0xFF;
    magic_input(&G);
    magic_input(&G);
    magic_input(&G);
}

static MapObj *foe_at(int i, int col, int row, int hp)
{
    MapObj *o = &G.obj[i];
    memset(o, 0, sizeof *o);
    o->col = (uint16_t)col;
    o->row = (uint8_t)row;
    o->type = 1;
    o->hp = (uint8_t)hp;
    if (i + 1 > G.nobj) G.nobj = i + 1;
    return o;
}

static void t_off(void)
{
    extra_reset();
    Game g;
    memset(&g, 0, sizeof g);
    g.sword = 1;
    g.level = 4;
    ck(damage_for_source(&g, 1) == 3, "off: training sword at level 4 is still 1+2");
    g.level = 0;
    g.sword = 7;
    ck(damage_for_source(&g, 1) == 127, "off: a sword id past 6 still clamps to the Enchantment sword");
    ck(damage_for_source(&g, 2) == 2 && damage_for_source(&g, 8) == 255, "off: the magic table is untouched");
    ck(damage_for_source(&g, EXTRA_HIT_SRC) == 0, "off: the extra hit source does no damage");
    memset(g.magic_count, 0xAB, 7);
    g.magic_sel = 8;
    g.btn2_edge = 0xFF;
    magic_input(&g);
    magic_input(&g);
    magic_input(&g);
    int same = 1;
    for (int i = 0; i < 7; i++) if (g.magic_count[i] != 0xAB) same = 0;
    ck(same && !g.magic_active, "off: selecting spell 8 does not read past the seven charges");
    uint8_t page[256];
    memset(page, 0x5A, sizeof page);
    page[0x92] = 7;
    extra_scrub_save(&g, page);
    ck(page[0x92] == 7, "off: a save is not rewritten");
}

static void t_catalogue(void)
{
    extra_reset();
    extra_set_enabled(1);
    ck(extra_spell_known(8) && extra_spell_known(9) && extra_spell_known(10) && extra_spell_known(11),
       "the four starter spells are loaded");
    ck(extra_sword_name(7, 0) && extra_sword_name(8, 0) && extra_sword_name(9, 0), "three starter swords");
    ck(extra_shield_name(7, 0) != NULL, "the Mirror shield");
    ck(extra_sword_section(7) == 0 && extra_sword_section(8) == 1 && extra_sword_section(9) == 2,
       "sword reaches: training, knight, enchantment");
    Game g;
    memset(&g, 0, sizeof g);
    g.sword = 7;
    g.level = 0;
    ck(damage_for_source(&g, 1) == 6, "Hunter base 6 at level 0");
    g.level = 4;
    ck(damage_for_source(&g, 1) == 8, "Hunter adds level/2");
    g.attack_type = 2;
    ck(damage_for_source(&g, 1) == 16, "a down-thrust still doubles");
    g.attack_type = 0;
    g.sword = 1;
    g.level = 0;
    ck(damage_for_source(&g, 1) == 1 && damage_for_source(&g, 4) == 8, "original sword and Fuego are unchanged while extras are on");
    uint8_t list[16];
    int n = 0;
    g.sword = 1;
    g.shield = 0;
    extra_append_gear(0, 1, &g, list, &n, 16);
    int cura = 0, hunter = 0;
    for (int i = 0; i < n; i++) {
        if (list[i] >= 32 && extra_spell_id_from_row(list[i]) == 10) cura = 1;
        if (list[i] == 16) hunter = 1;
    }
    ck(cura && !hunter, "Muralla sells Cura and not the Hunter blade");
    n = 0;
    extra_append_gear(0, 3, &g, list, &n, 16);
    hunter = 0;
    int cadena = 0;
    for (int i = 0; i < n; i++) {
        if (list[i] == 16) hunter = 1;
        if (list[i] >= 32 && extra_spell_id_from_row(list[i]) == 8) cadena = 1;
    }
    ck(hunter && cadena, "town 3 sells the Hunter blade and Cadena");
    n = 0;
    extra_append_gear(1, 6, &g, list, &n, 16);
    ck(n == 1 && list[0] == 6, "town 6 adds the Mirror shield as shield row 6");
    uint32_t price = 0;
    ck(extra_row_price(0, 3, 16, &price) && price == 7600, "Hunter costs 7600");
    ck(extra_row_price(0, 5, 17, &price) && price == 18000, "Tempest costs 18000");
    ck(extra_row_price(0, 7, 18, &price) && price == 46000, "Dawn costs 46000");
    ck(extra_row_price(1, 6, 6, &price) && price == 32000, "Mirror costs 32000");
    ck(extra_menu_label(16) && strstr(extra_menu_label(16), "Hunter"), "the shop names the Hunter blade");
    memset(&g, 0, sizeof g);
    g.sword = 1; g.shield = 1; g.magic_sel = 1;
    g.magic_count[0] = 3; g.magic_max[0] = 9;
    char sw[40], sh[40], mg[40];
    rpg_gear_text(&g, sw, sh, mg, (int)sizeof sw);
    ck(strcmp(sw, "Training Sword") == 0 && strcmp(sh, "Clay Shield") == 0, "the character page keeps the original names");
    ck(strcmp(mg, "Espada  3/9") == 0, "the character page keeps the original spell charges");
    extra_learn_id(&g, 8);
    g.sword = 7; g.shield = 7;
    rpg_gear_text(&g, sw, sh, mg, (int)sizeof sw);
    ck(strcmp(sw, "Hunter Blade") == 0, "the character page names the Hunter blade");
    ck(strcmp(sh, "Mirror Shield") == 0, "the character page names the Mirror shield");
    ck(strcmp(mg, "Cadena  5/5") == 0, "the character page names Cadena and its charges");
    ck(rpg_attack(&g) == 6, "the character page attack is the Hunter's slash");
    ck(rpg_touch_divisor(&g) == 32, "the character page divides Mirror touches by 32");
    g.sword = 9; g.level = 0; g.attack_bonus = 0; g.attack_type = 0;
    ck(rpg_attack(&g) == 48, "Dawn's base is what the page's attack line uses");
    FILE *f = fopen("extra.ini", "r");
    ck(f != NULL, "port/extra.ini is present for the player to edit");
    if (f) {
        char buf[4096];
        size_t got = fread(buf, 1, sizeof buf - 1, f);
        buf[got] = 0;
        fclose(f);
        ck(strstr(buf, "name=Cadena") && strstr(buf, "name=Orbe") && strstr(buf, "name=Dawn"),
           "extra.ini names the starter set");
    }
    const char *more = "[spell]\nid=12\nname=Nova\nbehavior=bolt\ndamage=20\nlife=4\nmax=2\nprice=100\ntown=9\n";
    ck(extra_parse(more) > 0 && extra_spell_known(12) && !strcmp(extra_spell_name(12), "Nova"),
       "a later record adds a spell by id");
}

static void t_spells(void)
{
    extra_reset();
    extra_set_enabled(1);
    world();
    boot();
    extra_learn_id(&G, 10);
    G.hp = 10;
    G.max_hp = 100;
    cast(10);
    ck(G.hp == 50, "Cura restores 40 life");
    ck(extra_charges_of(10) == 3, "Cura spends one charge");
    boot();
    extra_learn_id(&G, 11);
    G.hp = 100;
    cast(11);
    hero_damage(&G, 20);
    ck(G.hp == 90, "Escudo halves the next hit");
    for (int i = 0; i < 20; i++) magic_update(&G);
    hero_damage(&G, 20);
    ck(G.hp == 70, "the ward wears off");
    boot();
    extra_learn_id(&G, 8);
    cast(8);
    ck(G.magic_active == 0xFF && G.magic[0].live, "Cadena releases a bolt");
    int col = (int)G.magic[0].col + ((G.magic[0].dir & 1) ? 2 : -2);
    int row = G.magic[0].row;
    foe_at(0, col, row, 40);
    foe_at(1, col + 3, (row + 3) & 63, 40);
    magic_update(&G);
    ck((G.obj[0].hit & 0x1F) == EXTRA_HIT_SRC, "Cadena's bolt hits with the extra source");
    ck((G.obj[1].hit & 0x40) != 0, "Cadena chains to a nearby foe");
    enemy_take_damage(&G, &G.obj[0]);
    ck(G.obj[0].hp == 28, "Cadena hits for 12");
    boot();
    extra_learn_id(&G, 9);
    cast(9);
    int brow = G.magic[0].row;
    int bcol = G.magic[0].col;
    int ahead = (G.magic[0].dir & 1) ? bcol + 8 : bcol - 8;
    foe_at(0, ahead, (brow + 4) & 63, 30);
    for (int i = 0; i < 4; i++) magic_update(&G);
    ck(G.magic[0].row != brow, "Orbe steers toward the foe");
}

static void t_blades(void)
{
    extra_reset();
    extra_set_enabled(1);
    world();
    boot();
    G.sword = 9;
    G.attacking = 0xFF;
    G.attack_type = 2;
    G.attack_var = 2;
    G.hp = 10;
    G.max_hp = 100;
    int hc = game_hero_cell(&G);
    foe_at(0, 0, 0, 20);
    G.ring[game_ring_add(&G, hc, ring_w(&G))] = 0x80;
    sword_apply(&G);
    ck(G.hp == 11, "Dawn gives a life back when the blade connects");
    boot();
    G.sword = 8;
    G.attacking = 0xFF;
    G.attack_type = 0;
    G.attack_var = 1;
    sword_apply(&G);
    Magic fx;
    int sp = 0;
    ck(extra_fx_copy(&fx, &sp) == 1, "Tempest throws a spark on the swing");
}

static void t_save(void)
{
    extra_reset();
    extra_set_enabled(1);
    Game g;
    memset(&g, 0, sizeof g);
    g.sword = 3;
    g.shield = 2;
    g.shield_hp = 80;
    g.page[P_SHIELD_MAX] = 80;
    g.magic_sel = 1;
    extra_buy_sword(&g, 7);
    extra_buy_shield(&g, 7);
    extra_learn_id(&g, 8);
    ck(g.sword == 7 && g.shield == 7 && g.magic_sel == 8, "buying equips the extra gear");
    uint8_t page[256];
    memset(page, 0, sizeof page);
    page[0x92] = g.sword;
    page[0x93] = g.shield;
    page[0x9D] = g.magic_sel;
    page[0x94] = 0x84; page[0x95] = 0x03;             /* 900, the Mirror's full bar */
    extra_scrub_save(&g, page);
    ck(page[0x92] == 3 && page[0x93] == 2 && page[0x9D] == 1, "the .usr keeps the last original sword, shield and spell");
    ck(page[0x94] == 80 && page[0x96] == 80, "the .usr keeps the original shield's durability");
    const char *dir = "/tmp/zel-extra-test";
    char cmd[64];
    snprintf(cmd, sizeof cmd, "mkdir -p %s", dir);
    if (system(cmd) != 0) { ck(0, "temp dir"); return; }
    ck(extra_save_side(&g, dir, "HERO") == 0, "the sidecar is written");
    Game g2;
    memset(&g2, 0, sizeof g2);
    g2.sword = 3;
    g2.shield = 2;
    g2.magic_sel = 1;
    ck(extra_load_side(&g2, dir, "HERO") == 1, "the sidecar loads");
    ck(g2.sword == 7 && g2.shield == 7 && g2.magic_sel == 8, "the sidecar puts the extra gear back");
    ck(extra_charges_of(8) == 5, "Cadena's charges survive the sidecar");
    uint8_t listed[16];
    int n = extra_list_spells(&g2, listed, 0, 16);
    ck(n == 1 && listed[0] == 8, "the status list gains Cadena and nothing else");
    extra_set_enabled(0);
    ck(extra_save_side(&g2, dir, "HERO") == 0, "saving with the feature off drops the sidecar");
    FILE *f = fopen("/tmp/zel-extra-test/HERO.usr.extra", "rb");
    ck(f == NULL, "the sidecar file is gone");
    if (f) fclose(f);
}

static void t_config(void)
{
    Config c;
    config_init(&c);
    ck(c.extra_content == -1, "extra_content starts unset");
    ck(config_parse(&c, "extra_content=off\n") == 1 && c.extra_content == 0, "off parses");
    config_init(&c);
    ck(config_parse(&c, "extra_content=on\n") == 1 && c.extra_content == 1, "on parses");
    char buf[512];
    config_render(&c, buf, sizeof buf);
    ck(strstr(buf, "extra_content=on\n") != NULL, "the ini writes the key back");
}

int main(void)
{
    t_off();
    t_catalogue();
    t_spells();
    t_blades();
    t_save();
    t_config();
    printf("extra content: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
