/* test_skills_charms.c — attributes, the skill tree, charms and the side file.
 * Prints "skills: N passed" so tools/check_counts.sh keeps counting the
 * original eighteen binaries. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "skills.h"
#include "charms.h"
#include "rpg.h"
#include "config.h"
#include "player.h"
#include "enemy.h"

static int passed, failed;

static void ck(int ok, const char *msg)
{
    if (ok) { passed++; return; }
    failed++;
    fprintf(stderr, "FAIL %s\n", msg);
}

static void ck_u(unsigned got, unsigned want, const char *msg)
{
    if (got == want) { passed++; return; }
    failed++;
    fprintf(stderr, "FAIL %s (got %u want %u)\n", msg, got, want);
}

static SkillsState sk;
static CharmsState ch;
static Game g;

static void reset(void)
{
    memset(&sk, 0, sizeof sk);
    memset(&ch, 0, sizeof ch);
    memset(&g, 0, sizeof g);
    skills_bind(NULL);
    charms_bind(NULL);
}

static void arm_skills(void)
{
    skills_set_active(&sk, 1);
    skills_bind(&sk);
}

static void arm_charms(void)
{
    charms_set_active(&ch, 1);
    charms_bind(&ch);
}

static void test_defaults(void)
{
    reset();
    g.sword = 1; g.level = 0; g.max_hp = 80; g.hp = 80;
    ck_u(damage_for_source(&g, 1), 1, "training sword is still 1 with nothing bound");
    ck_u(skills_hp_cap(&g), 80, "the LIFE cap is max_hp while skills are off");
    ck(skills_magnet_pad() == 0, "pickup radius is unchanged while off");
    ck_u(skills_mitigate(&g, 8), 8, "iron skin does nothing while off");
    ck_u(skills_bonus_purse(10), 10, "purse math is identity while off");
    ck(skills_after_cast(&g) == 0, "a cast is not refunded while off");
    ck(skills_extra_step(&g) == 0, "no extra step while off");
    ck(skills_hasten_swing(&g) == 0, "the swing is not hastened while off");
    hero_damage(&g, 30);
    ck_u(g.hp, 50, "hero_damage is unchanged while off");
    int zx, zy, zw, zh;
    skills_zoom_box(320, 200, &zx, &zy, &zw, &zh);
    ck(zx == 48 && zy == 14 && zw == 224 && zh == 182, "the page box is the zoom=1 crop");
    ck(skills_cost(SK_SECOND_WIND) == 3 && skills_cost(SK_FLANK) == 1, "skill costs");
    ck(strcmp(skills_name(SK_SPELLBLADE), "Spellblade") == 0, "spellblade is named");
    ck(strcmp(charms_name(CHARM_VAMPIRE), "Vampire Ring") == 0, "vampire ring is named");
    ck(strcmp(mat_name(MAT_WING), "Bat Wing") == 0, "bat wing is named");
}

static void test_points(void)
{
    reset();
    arm_skills();
    skills_sync_level(&sk, 0);
    ck(sk.banked == 0 && sk.attr_unspent == 0 && sk.skill_unspent == 0, "level 0 grants nothing");
    skills_sync_level(&sk, 5);
    ck_u(sk.banked, 5, "five sage levels are banked");
    ck_u(sk.attr_unspent, 5, "five attribute points");
    ck_u(sk.skill_unspent, 5, "five skill points");
    skills_sync_level(&sk, 5);
    ck_u(sk.attr_unspent, 5, "syncing the same level does not grant again");
    skills_sync_level(&sk, 8);
    ck_u(sk.attr_unspent, 8, "later levels add the difference");
    ck_u(sk.skill_unspent, 8, "skill points follow the same difference");
    sk.attr_unspent = 12;
    for (int i = 0; i < 12; i++) ck(skills_spend_attr(&sk, SKILL_VITALITY), "vitality accepts a point");
    ck(!skills_spend_attr(&sk, SKILL_VITALITY), "vitality stops at 12");
    ck_u(skills_hp_cap(&g), g.max_hp + 72, "each vitality is 6 LIFE");
    skills_set_active(&sk, 0);
    ck_u(skills_hp_cap(&g), g.max_hp, "turning skills off hides the LIFE bonus");
    skills_set_active(&sk, 1);
    sk.skill_unspent = 2;
    ck(!skills_learn(&sk, SK_SECOND_WIND), "second wind costs 3 and 2 is not enough");
    sk.skill_unspent = 3;
    ck(skills_learn(&sk, SK_SECOND_WIND), "second wind is learned");
    ck(!skills_learn(&sk, SK_SECOND_WIND), "a skill is not learned twice");
    ck(skills_known(SK_SECOND_WIND), "the learned skill is visible");
}

static void test_respec(void)
{
    reset();
    arm_skills();
    sk.attr_unspent = 4;
    sk.skill_unspent = 4;
    skills_spend_attr(&sk, SKILL_STRENGTH);
    skills_spend_attr(&sk, SKILL_STRENGTH);
    skills_learn(&sk, SK_FLANK);
    g.almas = 100;
    g.cur_map = 1;
    ck(!skills_respec(&sk, &g, 0), "respec is refused outside town");
    ck_u(g.almas, 100, "a refused respec spends nothing");
    ck(sk.attr[SKILL_STRENGTH] == 2, "strength is still spent");
    ck(skills_respec(&sk, &g, 1), "town respec refunds");
    ck_u(g.almas, 0, "respec costs 100 almas");
    ck_u(sk.attr_unspent, 4, "attribute points came back");
    ck_u(sk.skill_unspent, 4, "skill points came back");
    ck(sk.attr[SKILL_STRENGTH] == 0 && !sk.learned[SK_FLANK], "the build was cleared");
    skills_spend_attr(&sk, SKILL_ARCANA);
    g.almas = 0;
    g.gold = 500;
    ck(skills_respec(&sk, &g, 1), "gold pays when almas do not");
    ck_u(g.gold, 0, "the gold fee is 500");
    skills_spend_attr(&sk, SKILL_ARCANA);
    g.gold = 0;
    ck(!skills_respec(&sk, &g, 1), "a broke hero cannot respec");
    ck(sk.attr[SKILL_ARCANA] == 1, "the point stays when the fee fails");
}

static void test_combat_skills(void)
{
    reset();
    arm_skills();
    g.max_hp = 100; g.hp = 100;
    sk.attr[SKILL_STRENGTH] = 1;
    ck_u(skills_scale_src(&g, 1, 1), 2, "one strength adds at least 1 to a 1-damage swing");
    sk.attr[SKILL_STRENGTH] = 8;
    ck_u(skills_scale_src(&g, 1, 8), 16, "eight strength adds a full extra swing");
    sk.attr[SKILL_ARCANA] = 5;
    ck_u(skills_scale_src(&g, 2, 2), 4, "arcana adds a fifth of spell damage per point");
    sk.learned[SK_IRON_SKIN] = 1;
    ck_u(skills_mitigate(&g, 8), 6, "iron skin takes a quarter off 8");
    ck_u(skills_mitigate(&g, 3), 3, "iron skin leaves a chip of damage alone");
    sk.learned[SK_SPELLBLADE] = 1;
    ck(skills_after_cast(&g) == 0, "the first cast at arcana 5 is not free");
    ck(sk.spellblade == 1, "spellblade armed");
    ck_u(skills_adjust_hit(&g, NULL, 1, 10), 26, "spellblade adds 6 + 2 arcana");
    ck_u(skills_adjust_hit(&g, NULL, 1, 10), 10, "spellblade is spent");
    sk.attr[SKILL_ARCANA] = 3;
    sk.casts = 0;
    sk.spellblade = 0;
    sk.learned[SK_SPELLBLADE] = 0;
    ck(skills_after_cast(&g) == 0, "arcana 3, cast 1 is paid");
    ck(skills_after_cast(&g) == 0, "arcana 3, cast 2 is paid");
    ck(skills_after_cast(&g) == 1, "the third cast is free at arcana 3");

    MapObj foe;
    memset(&foe, 0, sizeof foe);
    sk.learned[SK_FLANK] = 1;
    foe.hit = 0x80;
    foe.rcol = 20;
    g.hero_scr_col = 4;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 15, "a hit from behind is half again");
    foe.hit = 0;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 10, "the front is not a flank");
    sk.learned[SK_RIPOSTE] = 1;
    skills_note_guard(&g);
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 19, "riposte is half again plus 4");
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 10, "riposte is one swing");
    sk.learned[SK_EXECUTIONER] = 1;
    foe.hp = 12;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 20, "executioner doubles a foe on 12");
    foe.hp = 13;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 10, "13 LIFE is not an execute");
    sk.learned[SK_FOCUSED] = 1;
    /* body column equals rcol (not a flank). Roll is (2*17 + 6*13) % 100 = 12. */
    g.frame_no = 0;
    g.hero_scr_col = 2;
    foe.rcol = 6;
    foe.hp = 40;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 20, "roll 12 crits at 20 percent");
    g.frame_no = 1;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 10, "roll 43 misses a 20 percent crit");

    g.hp = 10;
    g.cur_map = 1;
    sk.learned[SK_SECOND_WIND] = 1;
    hero_damage(&g, 40);
    ck_u(g.hp, 1, "second wind leaves 1 LIFE");
    g.hp = 10;
    hero_damage(&g, 40);
    ck_u(g.hp, 0, "second wind is once per cave");
    g.hp = 10;
    g.cur_map = 2;
    hero_damage(&g, 40);
    ck_u(g.hp, 1, "a new cave arms second wind again");

    g.shield = 1;
    g.shield_hp = 20;
    sk.learned[SK_BULWARK] = 1;
    ck_u(skills_shield_loss(&g, 4), 2, "bulwark halves durability loss");
    sk.learned[SK_BLOOD] = 1;
    g.hp = 10;
    g.max_hp = 100;
    skills_on_dealt(&g, 16, 1);
    ck_u(g.hp, 12, "blood thief restores 1 per 8 damage");
    sk.learned[SK_MEDIC] = 1;
    sk.learned[SK_CONDUIT] = 1;
    sk.attr[SKILL_VITALITY] = 3;
    g.magic_sel = 1;
    g.magic_count[0] = 2;
    g.magic_max[0] = 6;
    g.hp = 10;
    skills_on_sword_kill(&g);
    ck_u(g.hp, 22, "battle medic heals 6 + 2 vitality");
    ck_u(g.magic_count[0], 3, "arcane conduit restores a charge");
    ck(skills_magnet_pad() == 0, "magnet is off until learned");
    sk.learned[SK_MAGNET] = 1;
    ck(skills_magnet_pad() == 2, "almas magnet adds two cells");
    sk.learned[SK_SWIFT] = 1;
    g.vstate = V_GROUND;
    ck(skills_extra_step(&g) == 1, "swift feet takes a second step");
    g.on_ladder = 1;
    ck(skills_extra_step(&g) == 0, "a ladder is not a swift step");
    ck(skills_bias_drop(2) == 2, "drop bias is off without treasure hunter");
    sk.learned[SK_TREASURE] = 1;
    ck(skills_bias_drop(2) == 0 && skills_bias_drop(3) == 3, "treasure hunter keeps the odd rolls");
    ck_u(skills_bonus_purse(10), 15, "treasure hunter adds half");
}

static void test_charms(void)
{
    reset();
    arm_charms();
    arm_skills();
    ck(charms_roll_material(1, 0, 0, 0) == MAT_WING, "a bat drops a wing");
    ck(charms_roll_material(1, 0, 40, 0) == -1, "salt 40 misses the 40 percent roll");
    ck(charms_roll_material(1, 0, 69, 1) == MAT_WING, "salt 69 still hits the lucky roll");
    ck(charms_roll_material(1, 0, 70, 1) == -1, "salt 70 misses the lucky roll");
    ck(charms_roll_material(1, 4, 0, 0) == -1, "an empty class drops nothing");
    g.frame_no = 0;
    g.exp = 0;
    charms_on_kill(&g, 1, 0);
    charms_on_kill(&g, 1, 0);
    ck_u(ch.mat[MAT_WING], 2, "two bat kills are two wings");
    g.exp = 27;
    charms_on_kill(&g, 1, 0);
    ck_u(ch.mat[MAT_WING], 2, "a missed roll adds nothing");
    charms_on_boss(&g);
    ck_u(ch.mat[MAT_HEART], 1, "a boss drops a heart");
    ck_u(ch.mat[MAT_FANG], 1, "a boss drops a fang");

    ch.mat[MAT_FANG] = 4;
    ch.mat[MAT_HEART] = 3;
    g.almas = 200;
    g.cur_map = 0x81;
    ck(!charms_craft(&ch, &g, CHARM_VAMPIRE, 0), "crafting is refused outside town");
    ck_u(g.almas, 200, "a refused craft spends no almas");
    ck(charms_craft(&ch, &g, CHARM_VAMPIRE, 1), "vampire ring crafts");
    ck(ch.owned[CHARM_VAMPIRE] == 1, "the ring is owned at rank 1");
    ck_u(g.almas, 170, "the craft spent 30 almas");
    ck_u(ch.mat[MAT_FANG], 2, "two fangs were spent");
    ck_u(ch.mat[MAT_HEART], 2, "one heart was spent");
    ck(!charms_craft(&ch, &g, CHARM_VAMPIRE, 1), "a charm is not crafted twice");
    ck(charms_upgrade(&ch, &g, CHARM_VAMPIRE, 1), "the ring upgrades");
    ck(ch.owned[CHARM_VAMPIRE] == 2, "the ring is rank 2");
    ck_u(g.almas, 125, "the upgrade spent 45 almas");
    ck(charms_equip(&ch, 0, CHARM_VAMPIRE), "slot 0 takes the ring");
    ck(!charms_equip(&ch, 1, CHARM_VAMPIRE), "the same charm does not fill two slots");
    ck(charms_wearing(CHARM_VAMPIRE), "the ring is worn");
    ck(charms_worn_rank(CHARM_VAMPIRE) == 2, "the worn rank is 2");
    g.hp = 10;
    g.max_hp = 100;
    charms_on_dealt(&g, 20, 1);
    ck_u(g.hp, 16, "rank 2 vampire restores 30 percent");
    charms_unequip(&ch, 0);
    ck(!charms_wearing(CHARM_VAMPIRE), "unequip clears the slot");

    ch.owned[CHARM_HAWK] = 1;
    ch.owned[CHARM_EXEC] = 1;
    ch.owned[CHARM_MISER] = 1;
    ch.owned[CHARM_MAGNET] = 1;
    charms_equip(&ch, 0, CHARM_HAWK);
    charms_equip(&ch, 1, CHARM_EXEC);
    charms_equip(&ch, 2, CHARM_MISER);
    ck(charms_first_empty(&ch) < 0, "three slots are full");
    ck(!charms_equip(&ch, 0, CHARM_MAGNET), "a full slot is not overwritten by equip");
    MapObj foe;
    memset(&foe, 0, sizeof foe);
    foe.hp = 24;
    g.frame_no = 1;
    g.hero_scr_col = 0;
    foe.rcol = 0;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 20, "the execution ring doubles 24 LIFE");
    foe.hp = 40;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 10, "roll 31 is not a hawk crit");
    g.frame_no = 0;
    ck_u(skills_adjust_hit(&g, &foe, 1, 10), 20, "hawk eye crits a zero roll");
    ck_u(skills_bonus_purse(10), 12, "miser rank 1 adds a quarter");
    ch.owned[CHARM_MISER] = 2;
    ck_u(skills_bonus_purse(10), 15, "miser rank 2 adds half");
    sk.learned[SK_TREASURE] = 1;
    ck_u(skills_bonus_purse(10), 22, "hunter then rank-2 miser");
    ck(skills_magnet_pad() == 0, "a magnet in the bag is not worn");
    charms_unequip(&ch, 0);
    charms_equip(&ch, 0, CHARM_MAGNET);
    ck(skills_magnet_pad() == 1, "magnet stone adds one cell");
    g.boss_map = 1;
    ch.slot[0] = CHARM_BOSS;
    ch.owned[CHARM_BOSS] = 1;
    ck_u(charms_outgoing(&g, 1, 10), 14, "boss cleaver adds 40 percent");
    g.on_hazard = 0xFF;
    ch.slot[0] = CHARM_WARD;
    ch.owned[CHARM_WARD] = 1;
    ck_u(charms_mitigate(&g, 8), 4, "warding halves hazard damage");
}

static void test_side_and_config(void)
{
    reset();
    char dir[] = "/tmp/skilltestXXXXXX";
    ck(mkdtemp(dir) != NULL, "temp dir");
    char ini[256];
    snprintf(ini, sizeof ini, "%s/zeliard.ini", dir);
    RpgSide side;
    memset(&side, 0, sizeof side);
    rpg_side_init(&side, ini);
    side.track = 1;
    side.kills[0][2] = 4;
    side.frames = 3;
    ck(rpg_side_save(&side) == 0, "a phase-1 side file saves");
    FILE *f = fopen(side.path, "r");
    char body[1024];
    size_t n = f ? fread(body, 1, sizeof body - 1, f) : 0;
    if (f) fclose(f);
    body[n] = 0;
    ck(strstr(body, "build ") == NULL && strstr(body, "sk_") == NULL, "empty build data is not written");
    ck(strstr(body, "ZELRPG1") != NULL, "the header stays ZELRPG1");

    const char *old =
        "ZELRPG1\n"
        "frames 9\n"
        "msec_x10 100\n"
        "k 2 1 7\n";
    f = fopen(side.path, "w");
    if (f) { fputs(old, f); fclose(f); }
    RpgSide loaded;
    memset(&loaded, 0, sizeof loaded);
    rpg_side_init(&loaded, ini);
    ck(rpg_side_load(&loaded) == 0, "an old side file loads");
    ck(loaded.kills[1][1] == 7 && loaded.frames == 9, "kill counts survive the upgrade");
    ck(loaded.skills.banked == 0 && loaded.charms.mat[0] == 0, "missing build lines stay zero");

    loaded.skills.active = 1;
    skills_sync_level(&loaded.skills, 4);
    loaded.skills.learned[SK_FLANK] = 1;
    loaded.skills.attr[SKILL_AGILITY] = 2;
    loaded.charms.mat[MAT_SLIME] = 3;
    loaded.charms.owned[CHARM_SAGE] = 1;
    loaded.charms.slot[1] = CHARM_SAGE;
    ck(rpg_side_save(&loaded) == 0, "the build is saved");
    RpgSide again;
    memset(&again, 0, sizeof again);
    rpg_side_init(&again, ini);
    rpg_side_load(&again);
    ck(again.kills[1][1] == 7, "kills are still there after the build save");
    ck(again.file_build == 2, "the file is marked build 2");
    ck_u(again.skills.banked, 4, "banked levels round-trip");
    ck_u(again.skills.attr_unspent, 4, "attribute points round-trip");
    ck(again.skills.learned[SK_FLANK] == 1, "flank round-trips");
    ck_u(again.skills.attr[SKILL_AGILITY], 2, "agility round-trips");
    ck_u(again.charms.mat[MAT_SLIME], 3, "slime cores round-trip");
    ck(again.charms.slot[1] == CHARM_SAGE && again.charms.owned[CHARM_SAGE] == 1, "the sage loop round-trips");

    g.level = 2;
    g.hp = 40;
    g.max_hp = 80;
    memset(g.page, 0x3C, sizeof g.page);
    ck(player_save_usr(&g, dir, "HERO") == 0, "usr save writes");
    char usr[256];
    snprintf(usr, sizeof usr, "%s/HERO.usr", dir);
    uint8_t before[256], after[256];
    f = fopen(usr, "rb");
    ck(f && fread(before, 1, 256, f) == 256, "usr is 256 bytes");
    if (f) fclose(f);
    skills_spend_attr(&loaded.skills, SKILL_VITALITY);
    ck(player_save_usr(&g, dir, "HERO") == 0, "usr save again");
    f = fopen(usr, "rb");
    ck(f && fread(after, 1, 256, f) == 256, "usr is still 256");
    if (f) fclose(f);
    ck(memcmp(before, after, 256) == 0, "spending a point does not touch NAME.USR");

    Config c;
    config_init(&c);
    ck(c.rpg_skills == -1 && c.rpg_charms == -1, "the toggles start unset");
    ck(config_parse(&c, "rpg_skills=on\nrpg_charms=off\n") == 2, "both toggles parse");
    ck(c.rpg_skills == 1 && c.rpg_charms == 0, "on and off stick");
    char out[512];
    config_render(&c, out, sizeof out);
    ck(strstr(out, "rpg_skills=on\n") != NULL, "rpg_skills=on is written");
    ck(strstr(out, "rpg_charms=off\n") != NULL, "rpg_charms=off is written");
    config_init(&c);
    ck(config_set(&c, "rpg_skills", "maybe") == 0 && c.rpg_skills == -1, "a bad value stays unset");

    remove(side.path);
    remove(usr);
    rmdir(dir);
}

static void test_page(void)
{
    reset();
    arm_skills();
    arm_charms();
    sk.attr_unspent = 1;
    sk.skill_unspent = 2;
    int tab = 0;
    ck(build_page_command(&sk, &ch, &g, &tab, RPG_CMD_RIGHT, 1, 1, 0) == 1, "right opens the next tab");
    ck(tab == 1, "tab 1 is skills");
    sk.cursor = 0;
    ck(build_page_command(&sk, &ch, &g, &tab, RPG_CMD_OK, 1, 1, 0) == 2, "enter spends vitality");
    ck(sk.attr[SKILL_VITALITY] == 1 && sk.attr_unspent == 0, "the point landed");
    ck(build_page_command(&sk, &ch, &g, &tab, RPG_CMD_TAB2, 1, 1, 0) == 1 && tab == 2, "3 would be charms, tab2 jumps");
    ck(build_page_command(&sk, &ch, &g, &tab, RPG_CMD_LEFT, 1, 0, 0) == 1, "left moves when only skills exist");

    enum { W = 320, H = 200 };
    static uint8_t src[W * H * 3];
    for (int i = 0; i < W * H; i++) { src[i * 3] = src[i * 3 + 1] = src[i * 3 + 2] = 9; }
    RpgSide side;
    memset(&side, 0, sizeof side);
    side.skills = sk;
    g.level = 1;
    g.hp = 40;
    g.max_hp = 80;
    RpgView view;
    memset(&view, 0, sizeof view);
    view.page = 1;
    view.scale = 1;
    view.g = &g;
    view.side = &side;
    view.tab = 1;
    view.skills_on = 1;
    view.charms_on = 1;
    const uint8_t *out = rpg_paint(src, W, H, &view);
    ck(out != src, "the skills page is a copy");
    const uint8_t *border = out + (4 * W + 4) * 3;
    ck(border[0] == 9 && border[1] == 9 && border[2] == 9, "the zoom border is left alone");
    const uint8_t *inside = out + (40 * W + 80) * 3;
    ck(!(inside[0] == 9 && inside[1] == 9 && inside[2] == 9), "the skills page draws inside the crop");
    view.tab = 2;
    const uint8_t *charms = rpg_paint(src, W, H, &view);
    const uint8_t *cb = charms + (4 * W + 4) * 3;
    ck(cb[0] == 9 && cb[1] == 9 && cb[2] == 9, "the charms page also stays inside the crop");
}

int main(void)
{
    test_defaults();
    test_points();
    test_respec();
    test_combat_skills();
    test_charms();
    test_side_and_config();
    test_page();
    skills_bind(NULL);
    charms_bind(NULL);
    printf("skills: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
