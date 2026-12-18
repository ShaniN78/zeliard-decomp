/* skills.c — attributes, the skill tree, and the character-page commands.
 * See skills.h and docs/SKILLS_CHARMS.md. */
#include "skills.h"
#include "charms.h"
#include "rpg.h"
#include "physics.h"
#include "player.h"
#include "extra.h"
#include <stdio.h>
#include <string.h>

static SkillsState *bound;

static const char *const ATTR_NAME[SKILL_ATTRS] = {
    "Vitality", "Strength", "Arcana", "Agility"
};

static const char *const SK_NAME[SKILL_COUNT] = {
    "Spellblade", "Flank", "Riposte", "Second Wind", "Almas Magnet",
    "Arcane Conduit", "Treasure Hunter", "Iron Skin", "Swift Feet",
    "Focused Strike", "Battle Medic", "Executioner", "Bulwark", "Blood Thief"
};

static const char *const SK_BLURB[SKILL_COUNT] = {
    "Next sword hit after a cast adds 6 + 2 Arcana",
    "Sword hits from behind deal half again",
    "Next sword hit after a block deals half again + 4",
    "Once a cave, a killing blow leaves a sliver of LIFE",
    "Almas and drops are picked up two cells further",
    "A sword kill restores one magic charge",
    "Drops, almas and gold pay half again",
    "Incoming damage loses a quarter",
    "Walking takes a second step",
    "Sword hits crit for double on a 20 percent roll",
    "A sword kill restores 6 + 2 Vitality LIFE",
    "A foe on 12 LIFE or less takes double",
    "The shield loses half as much durability",
    "Sword hits restore 1 LIFE per 8 damage"
};

static const int SK_COST[SKILL_COUNT] = {
    2, 1, 2, 3, 1, 2, 2, 2, 1, 2, 2, 2, 1, 2
};

void skills_set_active(SkillsState *s, int on) { if (s) s->active = on ? 1 : 0; }
void skills_bind(SkillsState *s) { bound = s; }
int  skills_active(void) { return bound && bound->active; }
int  skills_rules_on(void) { return skills_active() || charms_active(); }

const char *skills_attr_name(int attr)
{
    if (attr < 0 || attr >= SKILL_ATTRS) return "";
    return ATTR_NAME[attr];
}
const char *skills_name(int id)
{
    if (id < 0 || id >= SKILL_COUNT) return "";
    return SK_NAME[id];
}
const char *skills_blurb(int id)
{
    if (id < 0 || id >= SKILL_COUNT) return "";
    return SK_BLURB[id];
}
int skills_cost(int id)
{
    if (id < 0 || id >= SKILL_COUNT) return 0;
    return SK_COST[id];
}
int skills_known(int id)
{
    if (!bound || !bound->active || id < 0 || id >= SKILL_COUNT) return 0;
    return bound->learned[id] ? 1 : 0;
}

static void note(SkillsState *s, const char *t)
{
    if (!s) return;
    snprintf(s->note, sizeof s->note, "%s", t ? t : "");
}

void skills_sync_level(SkillsState *s, int level)
{
    if (!s || !s->active) return;
    if (level < 0) level = 0;
    if (level > 255) level = 255;
    if ((unsigned)level <= s->banked) return;
    unsigned gain = (unsigned)level - s->banked;
    s->attr_unspent = (uint16_t)(s->attr_unspent + gain);
    s->skill_unspent = (uint16_t)(s->skill_unspent + gain);
    s->banked = (uint16_t)level;
    s->dirty = 1;
}

int skills_spend_attr(SkillsState *s, int attr)
{
    if (!s || !s->active || attr < 0 || attr >= SKILL_ATTRS) return 0;
    if (!s->attr_unspent || s->attr[attr] >= SKILL_ATTR_CAP) return 0;
    s->attr[attr]++;
    s->attr_unspent--;
    s->dirty = 1;
    return 1;
}

int skills_learn(SkillsState *s, int id)
{
    if (!s || !s->active || id < 0 || id >= SKILL_COUNT) return 0;
    if (s->learned[id]) return 0;
    if (s->skill_unspent < SK_COST[id]) return 0;
    s->learned[id] = 1;
    s->skill_unspent = (uint16_t)(s->skill_unspent - SK_COST[id]);
    s->dirty = 1;
    return 1;
}

static void take_almas(Game *g, unsigned n)
{
    g->almas = (uint16_t)(g->almas - n);
    g->page[0x8B] = (uint8_t)g->almas;
    g->page[0x8C] = (uint8_t)(g->almas >> 8);
}

static void take_gold(Game *g, unsigned n)
{
    g->gold -= n;
    page_set_gold24(g->page, 0x85, g->gold);
}

int skills_respec(SkillsState *s, Game *g, int in_town)
{
    if (!s || !s->active || !g || !in_town) return 0;
    unsigned spent_a = 0, spent_s = 0;
    for (int i = 0; i < SKILL_ATTRS; i++) spent_a += s->attr[i];
    for (int i = 0; i < SKILL_COUNT; i++) if (s->learned[i]) spent_s += (unsigned)SK_COST[i];
    if (!spent_a && !spent_s) return 0;
    if (g->almas >= 100) take_almas(g, 100);
    else if (g->gold >= 500) take_gold(g, 500);
    else return 0;
    s->attr_unspent = (uint16_t)(s->attr_unspent + spent_a);
    s->skill_unspent = (uint16_t)(s->skill_unspent + spent_s);
    memset(s->attr, 0, sizeof s->attr);
    memset(s->learned, 0, sizeof s->learned);
    s->spellblade = 0;
    s->riposte = 0;
    s->dirty = 1;
    note(s, "Points refunded");
    return 1;
}

/* ----------------------------------------------------------- combat math */

static int melee_src(unsigned src) { return src == 0 || src == 1; }
static int spell_src(unsigned src)
{
    return src == 9 || src == EXTRA_HIT_SRC || (src >= 2 && src <= 8);
}

static unsigned clamp255(unsigned d) { return d > 255 ? 255 : d; }

static unsigned apply_strength(unsigned d, int str)
{
    if (str <= 0) return d;
    unsigned add = d * (unsigned)str / 8;
    if (add < (unsigned)str) add = (unsigned)str;
    return clamp255(d + add);
}

static unsigned apply_arcana(unsigned d, int arc)
{
    if (arc <= 0) return d;
    return clamp255(d + d * (unsigned)arc / 5);
}

unsigned skills_hp_cap(const Game *g)
{
    if (!g) return 0;
    if (!bound || !bound->active) return g->max_hp;
    unsigned cap = (unsigned)g->max_hp + (unsigned)bound->attr[SKILL_VITALITY] * 6u;
    if (cap > 65535u) cap = 65535u;
    return cap;
}

unsigned skills_regen_bonus(void)
{
    unsigned n = 0;
    if (bound && bound->active) n += (unsigned)bound->attr[SKILL_VITALITY] / 2u;
    n += (unsigned)charms_regen_extra();
    return n;
}

uint8_t skills_scale_src(const Game *g, unsigned src, uint8_t dmg)
{
    if ((!bound || !bound->active) && !charms_active()) return dmg;
    unsigned d = dmg;
    if (bound && bound->active) {
        if (melee_src(src)) d = apply_strength(d, bound->attr[SKILL_STRENGTH]);
        else if (spell_src(src)) d = apply_arcana(d, bound->attr[SKILL_ARCANA]);
    }
    d = charms_outgoing(g, src, d);
    return (uint8_t)clamp255(d);
}

static unsigned crit_roll(const Game *g, const MapObj *foe)
{
    unsigned rc = foe ? foe->rcol : 0;
    return (g->frame_no * 31u + (unsigned)g->hero_scr_col * 17u + rc * 13u) % 100u;
}

static int behind_foe(const Game *g, const MapObj *foe)
{
    if (!foe) return 0;
    int hero = (int)g->hero_scr_col + 4;
    int faces_right = (foe->hit & 0x80) != 0;
    int hero_left = hero < (int)foe->rcol;
    if (hero == (int)foe->rcol) return 0;
    return faces_right ? hero_left : !hero_left;
}

unsigned skills_adjust_hit(const Game *g, const MapObj *foe, unsigned src, unsigned d)
{
    if (!g) return d;
    if ((!bound || !bound->active) && !charms_active()) return d;
    if (bound && bound->active && bound->spellblade && src == 1 && skills_known(SK_SPELLBLADE)) {
        d += 6u + 2u * (unsigned)bound->attr[SKILL_ARCANA];
        bound->spellblade = 0;
    }
    if (src == 1 && skills_known(SK_FLANK) && behind_foe(g, foe)) d += d / 2;
    if (src == 1 && bound && bound->active && bound->riposte && skills_known(SK_RIPOSTE)) {
        d += d / 2 + 4;
        bound->riposte = 0;
    }
    int limit = 0;
    if (skills_known(SK_EXECUTIONER)) limit = 12;
    if (charms_exec_limit() > limit) limit = charms_exec_limit();
    if (limit && foe && foe->hp <= limit) d *= 2;
    int chance = 0;
    if (bound && bound->active) chance += (int)bound->attr[SKILL_AGILITY] * 4;
    if (skills_known(SK_FOCUSED)) chance += 20;
    if (charms_wearing(CHARM_HAWK)) chance += 15;
    if (chance > 75) chance = 75;
    if (chance > 0 && src == 1 && (int)crit_roll(g, foe) < chance) d *= 2;
    return d;
}

unsigned skills_mitigate(const Game *g, unsigned dmg)
{
    (void)g;
    if (!skills_known(SK_IRON_SKIN) || dmg < 4) return dmg;
    return dmg - dmg / 4;
}

unsigned skills_shield_loss(const Game *g, unsigned dmg)
{
    (void)g;
    if (!skills_known(SK_BULWARK) || dmg <= 1) return dmg;
    return dmg / 2;
}

void skills_note_guard(const Game *g)
{
    (void)g;
    if (!skills_known(SK_RIPOSTE) || !bound) return;
    bound->riposte = 1;
}

void skills_note_place(unsigned map_id)
{
    if (!bound || !bound->active) return;
    uint8_t m = (uint8_t)map_id;
    if (bound->place == m) return;
    bound->place = m;
    bound->wind_used = 0;
}

int skills_second_wind(Game *g)
{
    if (!g || !skills_known(SK_SECOND_WIND) || !bound || bound->wind_used) return 0;
    unsigned cap = skills_hp_cap(g);
    unsigned sliver = bound->attr[SKILL_VITALITY] >= 6 ? 8u : 1u;
    if (sliver > cap) sliver = cap;
    if (!sliver) sliver = 1;
    g->hp = (uint16_t)sliver;
    bound->wind_used = 1;
    return 1;
}

int skills_after_cast(Game *g)
{
    (void)g;
    if (!bound) return 0;
    if (!bound->active && !charms_active()) return 0;
    if (bound->active && skills_known(SK_SPELLBLADE)) bound->spellblade = 1;
    bound->casts++;
    int n = 0;
    if (bound->active) {
        int arc = bound->attr[SKILL_ARCANA];
        if (arc >= 6) n = 2;
        else if (arc >= 3) n = 3;
        else if (arc >= 1) n = 4;
    }
    if (charms_wearing(CHARM_SAGE) && (n == 0 || n > 2)) n = 2;
    if (n && (bound->casts % (unsigned)n) == 0) return 1;
    return 0;
}

static void heal_to(Game *g, unsigned add)
{
    if (!g || !add) return;
    unsigned cap = skills_hp_cap(g);
    if (g->hp >= cap) return;
    if ((unsigned)g->hp + add > cap) g->hp = (uint16_t)cap;
    else g->hp = (uint16_t)(g->hp + add);
}

static void restore_charges(Game *g, int n)
{
    if (!g || n <= 0) return;
    int sel = g->magic_sel;
    if (sel >= 1 && sel <= 7) {
        while (n > 0 && g->magic_count[sel - 1] < g->magic_max[sel - 1]) {
            g->magic_count[sel - 1]++;
            n--;
        }
        return;
    }
    while (n > 0 && extra_refund_one(g)) n--;
}

void skills_on_dealt(Game *g, unsigned dmg, unsigned src)
{
    if (!g || src != 1) return;
    if (skills_known(SK_BLOOD)) heal_to(g, dmg / 8);
    charms_on_dealt(g, dmg, src);
}

void skills_on_sword_kill(Game *g)
{
    if (!g) return;
    if (skills_known(SK_MEDIC)) {
        unsigned vit = bound ? bound->attr[SKILL_VITALITY] : 0;
        heal_to(g, 6u + 2u * vit);
    }
    int n = 0;
    if (skills_known(SK_CONDUIT)) n++;
    if (charms_wearing(CHARM_CONDUIT)) n++;
    if (n) restore_charges(g, n);
}

void skills_regen_magic(Game *g)
{
    if (!g || !charms_wearing(CHARM_SAGE)) return;
    restore_charges(g, 1);
}

int skills_magnet_pad(void)
{
    int n = 0;
    if (skills_known(SK_MAGNET)) n += 2;
    n += charms_magnet_extra();
    return n;
}

int skills_lucky_drops(void)
{
    if (skills_known(SK_TREASURE)) return 1;
    if (charms_wearing(CHARM_MISER)) return 1;
    return 0;
}

int skills_bias_drop(int roll)
{
    if (!skills_lucky_drops()) return roll;
    if (roll < 0) return roll;
    if ((roll & 1) == 0) return 0;
    return roll;
}

unsigned skills_bonus_purse(unsigned n)
{
    if (!n) return 0;
    int hunter = skills_known(SK_TREASURE);
    int miser = charms_worn_rank(CHARM_MISER);
    if (!hunter && miser <= 0) return n;
    if (hunter) n += n / 2;
    if (miser >= 2) n += n / 2;
    else if (miser == 1) n += n / 4;
    return n;
}

int skills_wants_extra_step(const Game *g)
{
    if (!g) return 0;
    if (skills_known(SK_SWIFT)) return 1;
    if (charms_wearing(CHARM_RUNNER)) return (g->frame_no & 1u) == 0;
    if (!bound || !bound->active) return 0;
    int agi = bound->attr[SKILL_AGILITY];
    if (agi < 2) return 0;
    int win = agi / 2;
    if (win > 4) win = 4;
    return (int)(g->frame_no % 4u) < win;
}

int skills_extra_step(const Game *g)
{
    if (!skills_wants_extra_step(g)) return 0;
    if (g->on_ladder || g->vstate != V_GROUND) return 0;
    return 1;
}

int skills_hasten_swing(const Game *g)
{
    (void)g;
    if (skills_known(SK_SWIFT)) return 1;
    if (charms_wearing(CHARM_RUNNER)) return 1;
    if (!bound || !bound->active) return 0;
    return bound->attr[SKILL_AGILITY] >= 4;
}

void skills_zoom_box(int bw, int bh, int *x, int *y, int *w, int *h)
{
    int zx = 0, zy = 0, zw = 0, zh = 0;
    if (bw > 0 && bh > 0) {
        if (bw > 320 && bw < 640) {
            zx = 48;
            zw = bw - 96;
            zy = 14;
            zh = bh - 14 - (200 - 14 - 182);
        } else {
            zy = 14 * bh / 200;
            zh = (14 + 182) * bh / 200 - zy;
            zx = 48 * bw / 320;
            zw = (48 + 224) * bw / 320 - zx;
        }
        if (zw < 0) zw = 0;
        if (zh < 0) zh = 0;
    }
    if (x) *x = zx;
    if (y) *y = zy;
    if (w) *w = zw;
    if (h) *h = zh;
}

/* -------------------------------------------------------------- side file */

int skills_side_used(const SkillsState *s)
{
    if (!s) return 0;
    if (s->banked || s->attr_unspent || s->skill_unspent) return 1;
    for (int i = 0; i < SKILL_ATTRS; i++) if (s->attr[i]) return 1;
    for (int i = 0; i < SKILL_COUNT; i++) if (s->learned[i]) return 1;
    return 0;
}

int skills_side_parse(SkillsState *s, const char *line)
{
    unsigned a, b, c, d;
    if (!s || !line) return 0;
    if (sscanf(line, "sk_bank %u", &a) == 1) { s->banked = (uint16_t)a; return 1; }
    if (sscanf(line, "sk_pts %u %u", &a, &b) == 2) {
        s->attr_unspent = (uint16_t)a;
        s->skill_unspent = (uint16_t)b;
        return 1;
    }
    if (sscanf(line, "sk_attr %u %u %u %u", &a, &b, &c, &d) == 4) {
        s->attr[0] = (uint8_t)(a > SKILL_ATTR_CAP ? SKILL_ATTR_CAP : a);
        s->attr[1] = (uint8_t)(b > SKILL_ATTR_CAP ? SKILL_ATTR_CAP : b);
        s->attr[2] = (uint8_t)(c > SKILL_ATTR_CAP ? SKILL_ATTR_CAP : c);
        s->attr[3] = (uint8_t)(d > SKILL_ATTR_CAP ? SKILL_ATTR_CAP : d);
        return 1;
    }
    if (sscanf(line, "sk_on %u", &a) == 1) {
        if (a < SKILL_COUNT) s->learned[a] = 1;
        return 1;
    }
    return 0;
}

void skills_side_write(FILE *f, const SkillsState *s)
{
    if (!f || !skills_side_used(s)) return;
    fprintf(f, "sk_bank %u\n", s->banked);
    fprintf(f, "sk_pts %u %u\n", s->attr_unspent, s->skill_unspent);
    fprintf(f, "sk_attr %u %u %u %u\n", s->attr[0], s->attr[1], s->attr[2], s->attr[3]);
    for (int i = 0; i < SKILL_COUNT; i++)
        if (s->learned[i]) fprintf(f, "sk_on %d\n", i);
}

/* ------------------------------------------------------- character page */

static int tab_count(int skills_on, int charms_on)
{
    return 1 + (skills_on ? 1 : 0) + (charms_on ? 1 : 0);
}

int build_page_command(SkillsState *sk, CharmsState *ch, Game *g, int *tab, int cmd,
                       int skills_on, int charms_on, int in_town)
{
    if (!tab || tab_count(skills_on, charms_on) <= 1) return 0;
    int n = tab_count(skills_on, charms_on);
    if (*tab < 0 || *tab >= n) *tab = 0;
    if (cmd == RPG_CMD_LEFT)  { *tab = (*tab + n - 1) % n; return 1; }
    if (cmd == RPG_CMD_RIGHT) { *tab = (*tab + 1) % n; return 1; }
    if (cmd == RPG_CMD_TAB0)  { *tab = 0; return 1; }
    if (cmd == RPG_CMD_TAB1 && n > 1) { *tab = 1; return 1; }
    if (cmd == RPG_CMD_TAB2 && n > 2) { *tab = 2; return 1; }

    int skills_tab = skills_on ? 1 : -1;
    int charms_tab = charms_on ? (skills_on ? 2 : 1) : -1;
    if (*tab == skills_tab && sk && sk->active) {
        int rows = SKILL_ATTRS + SKILL_COUNT;
        if (cmd == RPG_CMD_UP)   { sk->cursor = (uint8_t)((sk->cursor + rows - 1) % rows); return 1; }
        if (cmd == RPG_CMD_DOWN) { sk->cursor = (uint8_t)((sk->cursor + 1) % rows); return 1; }
        if (cmd == RPG_CMD_RESPEC) return skills_respec(sk, g, in_town) ? 2 : 0;
        if (cmd == RPG_CMD_OK) {
            if (sk->cursor < SKILL_ATTRS) {
                if (!skills_spend_attr(sk, sk->cursor)) {
                    note(sk, sk->attr_unspent ? "Attribute is at 12" : "No attribute points");
                    return 1;
                }
                note(sk, "Attribute raised");
                return 2;
            }
            int id = sk->cursor - SKILL_ATTRS;
            if (!skills_learn(sk, id)) {
                note(sk, sk->learned[id] ? "Already learned" : "Not enough skill points");
                return 1;
            }
            note(sk, "Skill learned");
            return 2;
        }
    }
    if (*tab == charms_tab && ch && ch->active) {
        int rows = CHARM_COUNT;
        if (cmd == RPG_CMD_UP)   { ch->cursor = (uint8_t)((ch->cursor + rows - 1) % rows); return 1; }
        if (cmd == RPG_CMD_DOWN) { ch->cursor = (uint8_t)((ch->cursor + 1) % rows); return 1; }
        int id = ch->cursor + 1;
        if (cmd == RPG_CMD_UPGRADE) {
            int ok = charms_upgrade(ch, g, id, in_town);
            return ok ? 2 : 1;
        }
        if (cmd == RPG_CMD_OK) {
            if (ch->owned[id] < 1) {
                int ok = charms_craft(ch, g, id, in_town);
                return ok ? 2 : 1;
            }
            int slot = charms_slot_of(ch, id);
            if (slot >= 0) {
                charms_unequip(ch, slot);
                snprintf(ch->note, sizeof ch->note, "Unequipped");
                return 2;
            }
            int empty = charms_first_empty(ch);
            if (empty < 0) {
                snprintf(ch->note, sizeof ch->note, "All three slots are full");
                return 1;
            }
            charms_equip(ch, empty, id);
            snprintf(ch->note, sizeof ch->note, "Equipped");
            return 2;
        }
    }
    return 0;
}

/* ----------------------------------------------------------------- paint */

static void paint_line(const RpgCanvas *c, int x, int y, const char *s, int r, int g, int b)
{
    rpg_canvas_text(c, x, y, s, r, g, b);
}

void skills_paint(const RpgCanvas *c, const SkillsState *s, const Game *g, int charms_on)
{
    if (!c || !s) return;
    int bw = c->scale > 0 ? c->w / c->scale : c->w;
    int bh = c->scale > 0 ? c->h / c->scale : c->h;
    int zx, zy, zw, zh;
    skills_zoom_box(bw, bh, &zx, &zy, &zw, &zh);
    if (zw < 48 || zh < 40) return;
    rpg_canvas_fill(c, zx, zy, zw, zh, 14, 18, 32, 236);
    rpg_canvas_stroke(c, zx, zy, zw, zh, 1, 196, 164, 90);
    int x = zx + 4, y = zy + 3;
    const char *bar = charms_on ? "1 Overview  2 Skills  3 Charms" : "1 Overview  2 Skills";
    paint_line(c, x, y, bar, 232, 206, 130);
    y += 9;
    char buf[64];
    snprintf(buf, sizeof buf, "Attr %u   Skill %u   Lv bank %u",
             s->attr_unspent, s->skill_unspent, s->banked);
    paint_line(c, x, y, buf, 148, 166, 188);
    y += 10;
    int y0 = y;
    for (int i = 0; i < SKILL_ATTRS; i++) {
        int sel = s->cursor == i;
        snprintf(buf, sizeof buf, "%s %u", ATTR_NAME[i], s->attr[i]);
        paint_line(c, x, y, buf, sel ? 232 : 236, sel ? 206 : 240, sel ? 130 : 244);
        y += 8;
    }
    if (g) {
        snprintf(buf, sizeof buf, "LIFE cap %u", skills_hp_cap(g));
        paint_line(c, x, y + 2, buf, 148, 166, 188);
    }
    y = y0;
    int xr = zx + zw / 2;
    for (int i = 0; i < SKILL_COUNT; i++) {
        int sel = s->cursor == SKILL_ATTRS + i;
        snprintf(buf, sizeof buf, "%s%s %d", s->learned[i] ? "+ " : "", SK_NAME[i], SK_COST[i]);
        paint_line(c, xr, y, buf, sel ? 232 : 236, sel ? 206 : 240, sel ? 130 : 244);
        y += 8;
        if (y + 8 > zy + zh - 18) break;
    }
    int id = s->cursor >= SKILL_ATTRS ? s->cursor - SKILL_ATTRS : -1;
    const char *blurb = id >= 0 ? SK_BLURB[id] : "Enter spends a point";
    rpg_canvas_text_fit(c, x, zy + zh - 16, zw - 8, blurb, 186, 198, 214);
    if (s->note[0]) rpg_canvas_text_fit(c, x, zy + zh - 8, zw - 8, s->note, 140, 214, 150);
}
