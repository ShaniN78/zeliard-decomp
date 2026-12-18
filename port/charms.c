/* charms.c — accessory slots, named monster drops and town crafting.
 * See charms.h and docs/SKILLS_CHARMS.md. */
#include "charms.h"
#include "skills.h"
#include "rpg.h"
#include "physics.h"
#include <stdio.h>
#include <string.h>

static CharmsState *bound;

static const char *const MAT_NAME[MAT_COUNT] = {
    "Slime Core", "Bat Wing", "Stone Shard", "Demon Fang", "Frost Crystal",
    "Ember Heart", "Silk Thread", "Scale", "Spirit Core", "Boss Heart"
};

static const char *const CH_NAME[CHARM_COUNT] = {
    "Vampire Ring", "Sage Loop", "Warding Band", "Hawk Eye", "Boss Cleaver",
    "Miser Ring", "Ember Signet", "Frost Signet", "Runner Loop", "Medic Charm",
    "Iron Band", "Magnet Stone", "Execution Ring", "Conduit Band"
};

static const char *const CH_BLURB[CHARM_COUNT] = {
    "Sword hits restore 15 percent LIFE, 30 upgraded",
    "Every second cast is free, and one charge returns over time",
    "Hazard damage is halved",
    "Crit chance rises by 15",
    "Hits on a boss deal 40 percent more",
    "Almas and gold pay a quarter more, half when upgraded",
    "Heat-cavern damage is halved and sword hits gain 3",
    "Damage taken drops by 2 and spells gain 3",
    "The sword finishes sooner and every other step is doubled",
    "The natural LIFE tick restores 4 more",
    "Damage taken drops by 3",
    "Pickup reach grows by one cell",
    "Foes on 24 LIFE or less take double",
    "A sword kill restores one magic charge"
};

/* Craft cost: almas, then two (material, count) pairs. A zero count ends it. */
typedef struct { int id, almas, m0, n0, m1, n1; } Recipe;
static const Recipe RECIPE[CHARM_COUNT] = {
    { CHARM_VAMPIRE, 30, MAT_FANG, 2, MAT_HEART, 1 },
    { CHARM_SAGE,    40, MAT_SPIRIT, 2, MAT_FROST, 1 },
    { CHARM_WARD,    25, MAT_SHARD, 2, MAT_SILK, 1 },
    { CHARM_HAWK,    20, MAT_WING, 2, MAT_FANG, 1 },
    { CHARM_BOSS,    80, MAT_HEART, 1, MAT_FANG, 2 },
    { CHARM_MISER,   20, MAT_SLIME, 3, 0, 0 },
    { CHARM_EMBER,   40, MAT_EMBER, 2, MAT_HEART, 1 },
    { CHARM_FROST,   40, MAT_FROST, 2, MAT_SHARD, 1 },
    { CHARM_RUNNER,  25, MAT_WING, 2, MAT_SILK, 1 },
    { CHARM_MEDIC,   30, MAT_SLIME, 2, MAT_SPIRIT, 1 },
    { CHARM_IRON,    35, MAT_SHARD, 3, 0, 0 },
    { CHARM_MAGNET,  15, MAT_SHARD, 2, MAT_WING, 1 },
    { CHARM_EXEC,    60, MAT_FANG, 1, MAT_HEART, 2 },
    { CHARM_CONDUIT, 45, MAT_SPIRIT, 2, MAT_EMBER, 1 },
};

/* Cavern 1..8, class 0..7. -1 is a class that leaves no material. */
static const int8_t DROP[8][8] = {
    { MAT_WING, MAT_SILK, MAT_SLIME, MAT_SHARD, -1, -1, -1, -1 },
    { MAT_SCALE, -1, MAT_SLIME, -1, MAT_WING, MAT_WING, -1, -1 },
    { MAT_SILK, -1, MAT_FANG, MAT_SHARD, -1, -1, -1, -1 },
    { MAT_SHARD, MAT_SLIME, MAT_FROST, MAT_FROST, MAT_SHARD, -1, -1, -1 },
    { MAT_SPIRIT, -1, MAT_SLIME, MAT_FANG, MAT_FROST, -1, -1, -1 },
    { MAT_SPIRIT, -1, MAT_SCALE, MAT_FANG, MAT_SHARD, -1, -1, -1 },
    { MAT_FANG, -1, MAT_EMBER, -1, MAT_EMBER, -1, -1, -1 },
    { MAT_FANG, -1, MAT_SHARD, MAT_SHARD, MAT_WING, -1, -1, -1 },
};

void charms_set_active(CharmsState *s, int on) { if (s) s->active = on ? 1 : 0; }
void charms_bind(CharmsState *s) { bound = s; }
int  charms_active(void) { return bound && bound->active; }

const char *charms_name(int id)
{
    if (id < 1 || id > CHARM_COUNT) return "";
    return CH_NAME[id - 1];
}
const char *charms_blurb(int id)
{
    if (id < 1 || id > CHARM_COUNT) return "";
    return CH_BLURB[id - 1];
}
const char *mat_name(int id)
{
    if (id < 0 || id >= MAT_COUNT) return "";
    return MAT_NAME[id];
}

int charms_wearing(int id)
{
    if (!bound || !bound->active || id < 1 || id > CHARM_COUNT) return 0;
    for (int i = 0; i < CHARM_SLOTS; i++) if (bound->slot[i] == id) return 1;
    return 0;
}

int charms_rank(const CharmsState *s, int id)
{
    if (!s || id < 1 || id > CHARM_COUNT) return 0;
    return s->owned[id];
}

int charms_worn_rank(int id)
{
    if (!charms_wearing(id) || !bound) return 0;
    return bound->owned[id];
}

int charms_roll_material(int cavern, int cls, unsigned salt, int lucky)
{
    if (cavern < 1 || cavern > 8 || cls < 0 || cls > 7) return -1;
    unsigned chance = lucky ? 70u : 40u;
    if ((salt % 100u) >= chance) return -1;
    return DROP[cavern - 1][cls];
}

static void add_mat(CharmsState *s, int id, int n)
{
    if (!s || id < 0 || id >= MAT_COUNT || n <= 0) return;
    unsigned v = (unsigned)s->mat[id] + (unsigned)n;
    s->mat[id] = (uint16_t)(v > 65535u ? 65535u : v);
    s->dirty = 1;
}

void charms_on_kill(const Game *g, int cavern, int cls)
{
    if (!bound || !bound->active || !g) return;
    unsigned salt = g->frame_no * 17u + (unsigned)cavern * 13u + (unsigned)cls * 7u + g->exp;
    int id = charms_roll_material(cavern, cls, salt, skills_lucky_drops());
    if (id < 0) return;
    add_mat(bound, id, 1);
}

void charms_on_boss(const Game *g)
{
    (void)g;
    if (!bound || !bound->active) return;
    add_mat(bound, MAT_HEART, 1);
    add_mat(bound, MAT_FANG, 1);
}

static int melee_src(unsigned src) { return src == 0 || src == 1; }
static int spell_src(unsigned src) { return src == 9 || src == 10 || (src >= 2 && src <= 8); }

unsigned charms_outgoing(const Game *g, unsigned src, unsigned d)
{
    if (!bound || !bound->active || !g) return d;
    if (melee_src(src) && charms_wearing(CHARM_EMBER)) d += 3;
    if (spell_src(src) && charms_wearing(CHARM_FROST)) d += 3;
    if (g->boss_map && charms_wearing(CHARM_BOSS)) d += d * 2 / 5;
    return d > 255 ? 255 : d;
}

unsigned charms_mitigate(const Game *g, unsigned dmg)
{
    if (!bound || !bound->active || !g || !dmg) return dmg;
    if (charms_wearing(CHARM_FROST) && dmg > 2) dmg -= 2;
    if (charms_wearing(CHARM_IRON) && dmg > 3) dmg -= 3;
    if (charms_wearing(CHARM_WARD) && g->on_hazard && dmg > 1) dmg /= 2;
    if (charms_wearing(CHARM_EMBER) && g->map && g->map->cavern == 7 && dmg > 1) dmg /= 2;
    return dmg;
}

void charms_on_dealt(Game *g, unsigned dmg, unsigned src)
{
    if (!g || src != 1 || !charms_wearing(CHARM_VAMPIRE)) return;
    int pct = charms_worn_rank(CHARM_VAMPIRE) >= 2 ? 30 : 15;
    unsigned heal = dmg * (unsigned)pct / 100u;
    if (!heal) return;
    unsigned cap = skills_hp_cap(g);
    if (g->hp >= cap) return;
    if ((unsigned)g->hp + heal > cap) g->hp = (uint16_t)cap;
    else g->hp = (uint16_t)(g->hp + heal);
}

int charms_magnet_extra(void) { return charms_wearing(CHARM_MAGNET) ? 1 : 0; }
int charms_regen_extra(void)  { return charms_wearing(CHARM_MEDIC) ? 4 : 0; }
int charms_exec_limit(void)   { return charms_wearing(CHARM_EXEC) ? 24 : 0; }

static const Recipe *recipe_of(int id)
{
    for (int i = 0; i < CHARM_COUNT; i++) if (RECIPE[i].id == id) return &RECIPE[i];
    return NULL;
}

static int pay_mats(CharmsState *s, const Recipe *r, int times)
{
    if (r->n0 && s->mat[r->m0] < (unsigned)r->n0 * (unsigned)times) return 0;
    if (r->n1 && s->mat[r->m1] < (unsigned)r->n1 * (unsigned)times) return 0;
    return 1;
}

static void spend_mats(CharmsState *s, const Recipe *r, int times)
{
    if (r->n0) s->mat[r->m0] = (uint16_t)(s->mat[r->m0] - r->n0 * times);
    if (r->n1) s->mat[r->m1] = (uint16_t)(s->mat[r->m1] - r->n1 * times);
}

static void take_almas(Game *g, unsigned n)
{
    g->almas = (uint16_t)(g->almas - n);
    g->page[0x8B] = (uint8_t)g->almas;
    g->page[0x8C] = (uint8_t)(g->almas >> 8);
}

static void fail(CharmsState *s, const char *t)
{
    if (s) snprintf(s->note, sizeof s->note, "%s", t);
}

int charms_craft(CharmsState *s, Game *g, int id, int in_town)
{
    if (!s || !s->active || !g) return 0;
    const Recipe *r = recipe_of(id);
    if (!r) return 0;
    if (s->owned[id]) { fail(s, "Already crafted"); return 0; }
    if (!in_town) { fail(s, "Crafting is in town"); return 0; }
    if (g->almas < r->almas) { fail(s, "Not enough almas"); return 0; }
    if (!pay_mats(s, r, 1)) { fail(s, "Missing materials"); return 0; }
    take_almas(g, (unsigned)r->almas);
    spend_mats(s, r, 1);
    s->owned[id] = 1;
    s->dirty = 1;
    snprintf(s->note, sizeof s->note, "Crafted %s", CH_NAME[id - 1]);
    return 1;
}

int charms_upgrade(CharmsState *s, Game *g, int id, int in_town)
{
    if (!s || !s->active || !g) return 0;
    const Recipe *r = recipe_of(id);
    if (!r) return 0;
    if (s->owned[id] != 1) { fail(s, s->owned[id] ? "Already upgraded" : "Craft it first"); return 0; }
    if (!in_town) { fail(s, "Upgrades are in town"); return 0; }
    unsigned fee = (unsigned)r->almas + (unsigned)r->almas / 2;
    if (g->almas < fee) { fail(s, "Not enough almas"); return 0; }
    if (!pay_mats(s, r, 1)) { fail(s, "Missing materials"); return 0; }
    take_almas(g, fee);
    spend_mats(s, r, 1);
    s->owned[id] = 2;
    s->dirty = 1;
    snprintf(s->note, sizeof s->note, "Upgraded %s", CH_NAME[id - 1]);
    return 1;
}

int charms_first_empty(const CharmsState *s)
{
    if (!s) return -1;
    for (int i = 0; i < CHARM_SLOTS; i++) if (!s->slot[i]) return i;
    return -1;
}

int charms_slot_of(const CharmsState *s, int id)
{
    if (!s || id < 1) return -1;
    for (int i = 0; i < CHARM_SLOTS; i++) if (s->slot[i] == id) return i;
    return -1;
}

int charms_equip(CharmsState *s, int slot, int id)
{
    if (!s || !s->active || slot < 0 || slot >= CHARM_SLOTS) return 0;
    if (id < 1 || id > CHARM_COUNT || s->owned[id] < 1) return 0;
    if (s->slot[slot] || charms_slot_of(s, id) >= 0) return 0;
    s->slot[slot] = (uint8_t)id;
    s->dirty = 1;
    return 1;
}

int charms_unequip(CharmsState *s, int slot)
{
    if (!s || !s->active || slot < 0 || slot >= CHARM_SLOTS || !s->slot[slot]) return 0;
    s->slot[slot] = 0;
    s->dirty = 1;
    return 1;
}

int charms_side_used(const CharmsState *s)
{
    if (!s) return 0;
    for (int i = 0; i < CHARM_SLOTS; i++) if (s->slot[i]) return 1;
    for (int i = 1; i <= CHARM_COUNT; i++) if (s->owned[i]) return 1;
    for (int i = 0; i < MAT_COUNT; i++) if (s->mat[i]) return 1;
    return 0;
}

int charms_side_parse(CharmsState *s, const char *line)
{
    unsigned a, b, c;
    if (!s || !line) return 0;
    if (sscanf(line, "ch_slot %u %u %u", &a, &b, &c) == 3) {
        s->slot[0] = (uint8_t)(a <= CHARM_COUNT ? a : 0);
        s->slot[1] = (uint8_t)(b <= CHARM_COUNT ? b : 0);
        s->slot[2] = (uint8_t)(c <= CHARM_COUNT ? c : 0);
        return 1;
    }
    if (sscanf(line, "ch_own %u %u", &a, &b) == 2) {
        if (a >= 1 && a <= CHARM_COUNT) s->owned[a] = (uint8_t)(b > 2 ? 2 : b);
        return 1;
    }
    if (sscanf(line, "ch_mat %u %u", &a, &b) == 2) {
        if (a < MAT_COUNT) s->mat[a] = (uint16_t)b;
        return 1;
    }
    return 0;
}

void charms_side_write(FILE *f, const CharmsState *s)
{
    if (!f || !charms_side_used(s)) return;
    fprintf(f, "ch_slot %u %u %u\n", s->slot[0], s->slot[1], s->slot[2]);
    for (int i = 1; i <= CHARM_COUNT; i++)
        if (s->owned[i]) fprintf(f, "ch_own %d %u\n", i, s->owned[i]);
    for (int i = 0; i < MAT_COUNT; i++)
        if (s->mat[i]) fprintf(f, "ch_mat %d %u\n", i, s->mat[i]);
}

static void line(const RpgCanvas *c, int x, int y, const char *s, int r, int g, int b)
{
    rpg_canvas_text(c, x, y, s, r, g, b);
}

void charms_paint(const RpgCanvas *c, const CharmsState *s, const Game *g, int skills_on)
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
    const char *bar = skills_on ? "1 Overview  2 Skills  3 Charms" : "1 Overview  2 Charms";
    line(c, x, y, bar, 232, 206, 130);
    y += 9;
    char buf[64];
    for (int i = 0; i < CHARM_SLOTS; i++) {
        if (s->slot[i]) snprintf(buf, sizeof buf, "Slot %d  %s", i + 1, CH_NAME[s->slot[i] - 1]);
        else snprintf(buf, sizeof buf, "Slot %d  empty", i + 1);
        line(c, x, y, buf, 236, 240, 244);
        y += 8;
    }
    y += 2;
    int shown = 0;
    for (int i = 0; i < MAT_COUNT; i++) {
        if (!s->mat[i]) continue;
        snprintf(buf, sizeof buf, "%s %u", MAT_NAME[i], s->mat[i]);
        line(c, x, y, buf, 186, 198, 214);
        y += 8;
        if (++shown >= 6) break;
    }
    if (!shown) line(c, x, y, "No materials yet", 148, 166, 188);
    int xr = zx + zw / 2;
    int yr = zy + 12;
    for (int i = 0; i < CHARM_COUNT; i++) {
        int id = i + 1;
        int sel = s->cursor == i;
        const char *mark = "";
        if (charms_slot_of(s, id) >= 0) mark = "Eq ";
        else if (s->owned[id] >= 2) mark = "2 ";
        else if (s->owned[id] == 1) mark = "+ ";
        snprintf(buf, sizeof buf, "%s%s", mark, CH_NAME[i]);
        line(c, xr, yr, buf, sel ? 232 : 236, sel ? 206 : 240, sel ? 130 : 244);
        yr += 8;
        if (yr + 8 > zy + zh - 28) break;
    }
    int id = s->cursor + 1;
    const Recipe *r = recipe_of(id);
    if (r) {
        snprintf(buf, sizeof buf, "%s  %da", CH_BLURB[id - 1], r->almas);
        rpg_canvas_text_fit(c, x, zy + zh - 16, zw - 8, buf, 186, 198, 214);
    }
    if (g) {
        snprintf(buf, sizeof buf, "%s   Almas %u",
                 (g->cur_map & 0x80) ? "In town" : "Town only", g->almas);
        rpg_canvas_text_fit(c, x, zy + zh - 8, zw - 8, s->note[0] ? s->note : buf, 140, 214, 150);
    }
}
