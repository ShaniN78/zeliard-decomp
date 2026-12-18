/* bounty.c — town bounty board and side quests. See bounty.h. */
#include "bounty.h"
#include "present.h"
#include "player.h"
#include "boss.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- catalogue */

static const BountyDef DEFS[BOUNTY_N] = {
    { 0, 1, BQ_HUNT,       2,  6, BQ_PAY_GOLD,   150, "Frog hunt",     "Defeat 6 frogs in cavern 1" },
    { 0, 1, BQ_ELITE,      BOSS_CRAB, 1, BQ_PAY_ALMAS, 40, "Cangrejo", "Slay Cangrejo" },
    { 0, 1, BQ_RELIC_GOLD, 0, 30, BQ_PAY_POTION,   0, "Malicia purse", "Collect 30 gold in one cavern 1 run" },
    { 0, 1, BQ_SURV_KILLS, 0,  8, BQ_PAY_MIGHT,  480, "No deaths",     "8 cavern 1 kills without dying" },

    { 1, 2, BQ_HUNT,       2,  5, BQ_PAY_GOLD,   250, "Slime hunt",    "Defeat 5 blue slimes in cavern 2" },
    { 1, 2, BQ_ELITE,      BOSS_TAKO, 1, BQ_PAY_ALMAS, 80, "Pulpo",    "Slay Pulpo" },
    { 1, 2, BQ_RELIC_COL,  0, 40, BQ_PAY_POTION,   0, "Deep Peligro",  "Reach column 40 in cavern 2" },
    { 1, 2, BQ_SURV_VISIT, 0,  1, BQ_PAY_REGEN,  480, "Walk Peligro",  "Enter cavern 2" },

    { 2, 3, BQ_HUNT,      -1, 10, BQ_PAY_GOLD,   400, "Bosque quarry", "Defeat 10 monsters in cavern 3" },
    { 2, 3, BQ_ELITE,      BOSS_TORI, 1, BQ_PAY_ALMAS, 150, "Pollo",   "Slay Pollo" },
    { 2, 3, BQ_RELIC_ALMAS,0, 15, BQ_PAY_GOLD,   400, "Almas cache",   "Collect 15 almas in one cavern 3 run" },
    { 2, 3, BQ_SURV_KILLS, 0, 12, BQ_PAY_MIGHT,  480, "Madera streak", "12 cavern 3 kills without dying" },

    { 3, 4, BQ_HUNT,       0,  4, BQ_PAY_GOLD,   500, "Shell hunt",    "Defeat 4 shell crawlers in cavern 4" },
    { 3, 4, BQ_ELITE,      BOSS_ZELA, 1, BQ_PAY_ALMAS, 200, "Agar",    "Slay Agar" },
    { 3, 4, BQ_RELIC_COL,  0, 50, BQ_PAY_POTION,   0, "Ice passage",   "Reach column 50 in cavern 4" },
    { 3, 4, BQ_SURV_VISIT, 0,  1, BQ_PAY_REGEN,  480, "Walk Helada",   "Enter cavern 4" },

    { 4, 5, BQ_HUNT,      -1,  8, BQ_PAY_GOLD,   700, "Tumba quarry",  "Defeat 8 monsters in cavern 5" },
    { 4, 5, BQ_ELITE,      BOSS_MEDA, 1, BQ_PAY_ALMAS, 300, "Vista",   "Slay Vista" },
    { 4, 5, BQ_RELIC_GOLD, 0, 80, BQ_PAY_POTION,   0, "Flood purse",   "Collect 80 gold in one cavern 5 run" },
    { 4, 5, BQ_SURV_KILLS, 0, 10, BQ_PAY_MIGHT,  480, "Tide streak",   "10 cavern 5 kills without dying" },

    { 5, 6, BQ_HUNT,       2,  4, BQ_PAY_GOLD,   900, "Fish hunt",     "Defeat 4 flying fish in cavern 6" },
    { 5, 6, BQ_ELITE,      BOSS_LEGA, 1, BQ_PAY_ALMAS, 400, "Tarso",   "Slay Tarso" },
    { 5, 6, BQ_RELIC_ALMAS,0, 25, BQ_PAY_GOLD,   900, "Almas vein",    "Collect 25 almas in one cavern 6 run" },
    { 5, 6, BQ_SURV_VISIT, 0,  1, BQ_PAY_REGEN,  480, "Walk Dorado",   "Enter cavern 6" },

    { 6, 7, BQ_HUNT,      -1,  6, BQ_PAY_GOLD,  1200, "Llama quarry",  "Defeat 6 monsters in cavern 7" },
    { 6, 7, BQ_ELITE,      BOSS_DRGN, 1, BQ_PAY_ALMAS, 600, "Dragon",  "Slay the Dragon" },
    { 6, 7, BQ_RELIC_COL,  0, 30, BQ_PAY_POTION,   0, "Heat passage",  "Reach column 30 in cavern 7" },
    { 6, 7, BQ_SURV_KILLS, 0,  8, BQ_PAY_MIGHT,  480, "Flame streak",  "8 cavern 7 kills without dying" },

    { 7, 8, BQ_HUNT,      -1,  5, BQ_PAY_GOLD,  1600, "Pureza quarry", "Defeat 5 monsters in cavern 8" },
    { 7, 8, BQ_ELITE,      BOSS_AKMA, 1, BQ_PAY_ALMAS, 800, "Alguien", "Slay Alguien" },
    { 7, 8, BQ_RELIC_ALMAS,0, 40, BQ_PAY_POTION,   0, "Last cache",    "Collect 40 almas in one cavern 8 run" },
    { 7, 8, BQ_SURV_VISIT, 0,  1, BQ_PAY_REGEN,  480, "Walk Pureza",   "Enter cavern 8" },
};

static const char *const REGION_NAME[BOUNTY_REGIONS] = {
    "Muralla", "Satono", "Bosque", "Helada", "Tumba", "Dorado", "Llama", "Pureza"
};
static const char *const TOWN_NAME[10] = {
    "Castle", "Muralla", "Satono", "Bosque", "Helada",
    "Tumba", "Dorado", "Llama", "Pureza", "Esco"
};
static const char *const SAGE_NAME[BOUNTY_SAGES] = {
    "Marid", "Yasmin", "Hajjar", "Chiriga", "Hisham", "Maryam", "Saied", "Indihar"
};
static const uint8_t SAGE_BIT[BOUNTY_SAGES] = {
    0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01
};
/* docs/STATE_PAGE.md: the nine boss-defeated story bytes, in that order. */
static const struct { uint8_t addr; const char *name; } BOSS_FLAG[BOUNTY_BOSSES] = {
    { 0x00, "Cangrejo" }, { 0x08, "Pulpo" }, { 0x10, "Pollo" },
    { 0x18, "Agar" },     { 0x20, "Vista" }, { 0x28, "Tarso" },
    { 0x30, "Paguro" },   { 0x32, "Dragon" }, { 0x47, "Alguien" }
};

static Bounty *bound;

int  bounty_count(void) { return BOUNTY_N; }
const BountyDef *bounty_def(int id)
{
    return (id >= 0 && id < BOUNTY_N) ? &DEFS[id] : NULL;
}
int bounty_find(int region, int kind)
{
    for (int i = 0; i < BOUNTY_N; i++)
        if (DEFS[i].region == region && DEFS[i].kind == kind) return i;
    return -1;
}
const char *bounty_region_name(int region)
{
    return (region >= 0 && region < BOUNTY_REGIONS) ? REGION_NAME[region] : "";
}
const char *bounty_town_name(int town_index)
{
    return (town_index >= 0 && town_index < 10) ? TOWN_NAME[town_index] : "";
}
int bounty_region_for_town(int town_index)
{
    switch (town_index) {
    case 0: case 1: return 0;
    case 2: return 1;
    case 3: return 2;
    case 4: return 3;
    case 5: return 4;
    case 6: return 5;
    case 7: return 6;
    case 8: case 9: return 7;
    default: return -1;
    }
}
int bounty_region_for_cavern(int cavern)
{
    return (cavern >= 1 && cavern <= BOUNTY_REGIONS) ? cavern - 1 : -1;
}

void bounty_init(Bounty *b)
{
    if (!b) return;
    memset(b, 0, sizeof *b);
    for (int i = 0; i < BOUNTY_ACTIVE_MAX; i++) b->active[i] = -1;
    b->cursor = -1;
    b->region = -1;
    b->town_index = -1;
}
void bounty_set_enabled(Bounty *b, int on)
{
    if (b) b->enabled = on ? 1 : 0;
}
void bounty_bind(Bounty *b) { bound = b; }

int bounty_state(const Bounty *b, int id)
{
    if (!b || id < 0 || id >= BOUNTY_N) return BQ_OFFERED;
    return b->state[id];
}
int bounty_progress(const Bounty *b, int id)
{
    if (!b || id < 0 || id >= BOUNTY_N) return 0;
    return b->progress[id];
}
int bounty_active_count(const Bounty *b)
{
    if (!b) return 0;
    int n = 0;
    for (int i = 0; i < BOUNTY_ACTIVE_MAX; i++) if (b->active[i] >= 0) n++;
    return n;
}
int bounty_bless_kind(const Bounty *b) { return b ? b->bless : 0; }
int bounty_bless_left(const Bounty *b) { return b ? b->bless_left : 0; }
const char *bounty_toast(const Bounty *b)
{
    if (!b || b->toast_left <= 0) return "";
    return b->toast;
}

/* ---------------------------------------------------------------- progress */

static void toast(Bounty *b, const char *s)
{
    snprintf(b->toast, sizeof b->toast, "%s", s ? s : "");
    b->toast_left = 70;
}

static int slot_of(const Bounty *b, int id)
{
    for (int i = 0; i < BOUNTY_ACTIVE_MAX; i++) if (b->active[i] == id) return i;
    return -1;
}
static void clear_slot(Bounty *b, int id)
{
    int s = slot_of(b, id);
    if (s >= 0) b->active[s] = -1;
}
static int take_slot(Bounty *b, int id)
{
    if (slot_of(b, id) >= 0) return 1;
    for (int i = 0; i < BOUNTY_ACTIVE_MAX; i++)
        if (b->active[i] < 0) { b->active[i] = id; return 1; }
    return 0;
}

static void complete(Bounty *b, int id)
{
    if (b->state[id] != BQ_ACTIVE) return;
    b->state[id] = BQ_READY;
    b->progress[id] = (uint16_t)DEFS[id].goal;
    b->dirty = 1;
    char buf[80];
    snprintf(buf, sizeof buf, "Complete: %s", DEFS[id].title);
    toast(b, buf);
}

static void advance_to(Bounty *b, int id, int value)
{
    if (!b->enabled || b->state[id] != BQ_ACTIVE) return;
    int goal = DEFS[id].goal;
    if (value < 0) value = 0;
    if (value > goal) value = goal;
    if (value == (int)b->progress[id]) return;
    b->progress[id] = (uint16_t)value;
    b->dirty = 1;
    if (value >= goal) complete(b, id);
    else {
        char buf[80];
        snprintf(buf, sizeof buf, "%s %d/%d", DEFS[id].title, value, goal);
        toast(b, buf);
    }
}

static int relic_kind(int kind)
{
    return kind == BQ_RELIC_GOLD || kind == BQ_RELIC_ALMAS || kind == BQ_RELIC_COL;
}

int bounty_accept(Bounty *b, int id)
{
    if (!b || !b->enabled) return -4;
    if (id < 0 || id >= BOUNTY_N) return -2;
    if (b->state[id] != BQ_OFFERED) return -3;
    if (!take_slot(b, id)) return -1;
    b->state[id] = BQ_ACTIVE;
    b->progress[id] = 0;
    b->dirty = 1;
    char buf[80];
    snprintf(buf, sizeof buf, "Accepted: %s", DEFS[id].title);
    toast(b, buf);
    return 0;
}

static int give_potion(Game *g, int id)
{
    if (id < 0) id = 0;
    if (id > 7) id = 7;
    for (int i = 0; i < 5; i++) {
        if (!g->page[P_POTIONS + i]) {
            g->page[P_POTIONS + i] = (uint8_t)(id + 1);
            return 1;
        }
    }
    return 0;
}

int bounty_turn_in(Bounty *b, int id, Game *g)
{
    if (!b || !b->enabled) return -3;
    if (id < 0 || id >= BOUNTY_N) return -2;
    if (b->state[id] != BQ_READY) return -1;
    const BountyDef *d = &DEFS[id];
    int needs = d->pay == BQ_PAY_GOLD || d->pay == BQ_PAY_ALMAS || d->pay == BQ_PAY_POTION;
    if (needs && !g) return -4;
    int bag_full = 0;
    if (g && d->pay == BQ_PAY_GOLD) {
        unsigned long v = (unsigned long)g->gold + (unsigned)d->pay_n;
        g->gold = v > 0xFFFFFFul ? 0xFFFFFFu : (uint32_t)v;
    } else if (g && d->pay == BQ_PAY_ALMAS) {
        unsigned v = (unsigned)g->almas + (unsigned)d->pay_n;
        g->almas = v > 65535u ? 65535u : (uint16_t)v;
    } else if (g && d->pay == BQ_PAY_POTION) {
        bag_full = !give_potion(g, d->pay_n);
    } else if (d->pay == BQ_PAY_MIGHT || d->pay == BQ_PAY_REGEN) {
        b->bless = d->pay;
        b->bless_left = d->pay_n > 0 ? d->pay_n : 1;
        b->regen_div = 0;
    }
    if (g && needs) player_page_push(g);
    b->state[id] = BQ_DONE;
    clear_slot(b, id);
    b->dirty = 1;
    char buf[80];
    if (bag_full) snprintf(buf, sizeof buf, "Reward: %s (bag full)", d->title);
    else snprintf(buf, sizeof buf, "Reward: %s", d->title);
    toast(b, buf);
    if (b->cursor == id) b->cursor = -1;
    return 0;
}

void bounty_note_kill(Bounty *b, int cavern, int cls)
{
    if (!b || !b->enabled) return;
    for (int id = 0; id < BOUNTY_N; id++) {
        if (b->state[id] != BQ_ACTIVE || DEFS[id].cavern != cavern) continue;
        if (DEFS[id].kind == BQ_HUNT && (DEFS[id].arg < 0 || DEFS[id].arg == cls))
            advance_to(b, id, (int)b->progress[id] + 1);
        if (DEFS[id].kind == BQ_SURV_KILLS && !b->run_dead)
            advance_to(b, id, (int)b->progress[id] + 1);
    }
}
void bounty_note_boss(Bounty *b, int ai)
{
    if (!b || !b->enabled) return;
    for (int id = 0; id < BOUNTY_N; id++)
        if (b->state[id] == BQ_ACTIVE && DEFS[id].kind == BQ_ELITE && DEFS[id].arg == ai)
            complete(b, id);
}
void bounty_note_death(Bounty *b)
{
    if (!b || !b->enabled) return;
    b->run_dead = 1;
    int wiped = 0;
    for (int id = 0; id < BOUNTY_N; id++) {
        if (b->state[id] != BQ_ACTIVE) continue;
        if (DEFS[id].kind != BQ_SURV_KILLS && !relic_kind(DEFS[id].kind)) continue;
        if (!b->progress[id]) continue;
        b->progress[id] = 0;
        wiped = 1;
        b->dirty = 1;
    }
    if (wiped) toast(b, "Bounty run lost");
}
void bounty_begin_run(Bounty *b, int cavern, unsigned gold, unsigned almas)
{
    if (!b || !b->enabled) return;
    b->run_on = 1;
    b->run_cav = cavern;
    b->run_gold = gold;
    b->run_almas = almas;
    b->run_dead = 0;
    for (int id = 0; id < BOUNTY_N; id++) {
        if (b->state[id] != BQ_ACTIVE || DEFS[id].cavern != cavern) continue;
        if (relic_kind(DEFS[id].kind)) b->progress[id] = 0;
        if (DEFS[id].kind == BQ_SURV_VISIT) advance_to(b, id, 1);
    }
}
void bounty_note_run(Bounty *b, int cavern, unsigned gold, unsigned almas, int col)
{
    if (!b || !b->enabled || !b->run_on || b->run_dead || b->run_cav != cavern) return;
    unsigned dg = gold > b->run_gold ? gold - b->run_gold : 0;
    unsigned da = almas > b->run_almas ? almas - b->run_almas : 0;
    for (int id = 0; id < BOUNTY_N; id++) {
        if (b->state[id] != BQ_ACTIVE || DEFS[id].cavern != cavern) continue;
        if (DEFS[id].kind == BQ_RELIC_GOLD) advance_to(b, id, (int)dg);
        else if (DEFS[id].kind == BQ_RELIC_ALMAS) advance_to(b, id, (int)da);
        else if (DEFS[id].kind == BQ_RELIC_COL) advance_to(b, id, col);
    }
}
void bounty_end_run(Bounty *b)
{
    if (!b || !b->enabled) return;
    b->run_on = 0;
    b->run_dead = 0;
    for (int id = 0; id < BOUNTY_N; id++)
        if (b->state[id] == BQ_ACTIVE && relic_kind(DEFS[id].kind))
            b->progress[id] = 0;
}
void bounty_observe_cave(Bounty *b, int cavern, int ai, int boss_up, int dead,
                         unsigned gold, unsigned almas, int col)
{
    if (!b || !b->enabled) return;
    b->in_town = 0;
    if (cavern >= 1 && cavern <= BOUNTY_REGIONS) {
        if (!b->run_on || b->run_cav != cavern)
            bounty_begin_run(b, cavern, gold, almas);
        bounty_note_run(b, cavern, gold, almas, col);
        if (boss_up && !b->saw_boss) bounty_note_boss(b, ai);
        if (dead && !b->saw_dead) bounty_note_death(b);
    }
    b->saw_boss = boss_up ? 1 : 0;
    b->saw_dead = dead ? 1 : 0;
}

void bounty_hook_town(int town_index)
{
    if (!bound || !bound->enabled || town_index < 0) return;
    if (!bound->in_town) bounty_end_run(bound);
    bound->in_town = 1;
    bound->town_index = town_index;
    bound->saw_boss = 0;
    bound->saw_dead = 0;
}
void bounty_hook_kill(int cavern, int cls)
{
    if (bound) bounty_note_kill(bound, cavern, cls);
}
int bounty_hook_might(void)
{
    return bound && bound->enabled && bound->bless == BQ_PAY_MIGHT && bound->bless_left > 0;
}

void bounty_tick(Bounty *b)
{
    if (!b || !b->enabled) return;
    if (b->toast_left > 0) b->toast_left--;
    if (b->bless == BQ_PAY_MIGHT && b->bless_left > 0 && --b->bless_left == 0)
        b->bless = 0;
}
int bounty_regen_due(Bounty *b)
{
    if (!b || !b->enabled || b->bless != BQ_PAY_REGEN || b->bless_left <= 0) return 0;
    if (--b->bless_left == 0) b->bless = 0;
    if (++b->regen_div < 16) return 0;
    b->regen_div = 0;
    return 1;
}

/* ---------------------------------------------------------------- story */

void bounty_story(const uint8_t page[256], BountyStory *out)
{
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!page) {
        snprintf(out->sages_met, sizeof out->sages_met, "none");
        snprintf(out->bosses_down, sizeof out->bosses_down, "none");
        return;
    }
    size_t so = 0, bo = 0;
    out->sages_met[0] = 0;
    out->bosses_down[0] = 0;
    for (int i = 0; i < BOUNTY_SAGES; i++) {
        if (!(page[P_SAGES] & SAGE_BIT[i])) continue;
        out->sages++;
        if (so + 1 >= sizeof out->sages_met) break;
        int w = snprintf(out->sages_met + so, sizeof out->sages_met - so, "%s%s",
                         so ? " " : "", SAGE_NAME[i]);
        if (w > 0) so += (size_t)w;
    }
    out->tears = page[0xA0];
    if (out->tears > BOUNTY_TEARS) out->tears = BOUNTY_TEARS;
    for (int i = 0; i < BOUNTY_BOSSES; i++) {
        if (!page[BOSS_FLAG[i].addr]) continue;
        out->bosses++;
        if (bo + 1 >= sizeof out->bosses_down) break;
        int w = snprintf(out->bosses_down + bo, sizeof out->bosses_down - bo, "%s%s",
                         bo ? " " : "", BOSS_FLAG[i].name);
        if (w > 0) bo += (size_t)w;
    }
    if (!out->sages_met[0]) snprintf(out->sages_met, sizeof out->sages_met, "none");
    if (!out->bosses_down[0]) snprintf(out->bosses_down, sizeof out->bosses_down, "none");
}

/* ---------------------------------------------------------------- the board */

static void reward_text(const BountyDef *d, char *out, size_t n)
{
    switch (d->pay) {
    case BQ_PAY_GOLD:   snprintf(out, n, "%dg", d->pay_n); break;
    case BQ_PAY_ALMAS:  snprintf(out, n, "%da", d->pay_n); break;
    case BQ_PAY_POTION: snprintf(out, n, "potion"); break;
    case BQ_PAY_MIGHT:  snprintf(out, n, "might"); break;
    case BQ_PAY_REGEN:  snprintf(out, n, "regen"); break;
    default:            snprintf(out, n, "-"); break;
    }
}
static void contract_text(const Bounty *b, int id, char *out, size_t n)
{
    const BountyDef *d = &DEFS[id];
    char pay[16];
    reward_text(d, pay, sizeof pay);
    const char *mark = "  ";
    if (b->state[id] == BQ_READY) mark = "! ";
    else if (b->state[id] == BQ_DONE) mark = "* ";
    else if (b->state[id] == BQ_ACTIVE) mark = "> ";
    int prog = b->progress[id];
    if (b->state[id] == BQ_READY || b->state[id] == BQ_DONE) prog = d->goal;
    snprintf(out, n, "%s%-14s %2d/%-2d %s", mark, d->title, prog, d->goal, pay);
}

#define LINE_N 28
typedef struct { int id; char text[72]; } Line;
static Line g_lines[LINE_N];
static int g_nlines;

static void add_line(int id, const char *text)
{
    if (g_nlines >= LINE_N) return;
    Line *L = &g_lines[g_nlines++];
    L->id = id;
    snprintf(L->text, sizeof L->text, "%s", text ? text : "");
}
static int listed(int id)
{
    for (int i = 0; i < g_nlines; i++) if (g_lines[i].id == id) return 1;
    return 0;
}
static void rebuild(const Bounty *b, const uint8_t page[256])
{
    g_nlines = 0;
    if (!b) return;
    char buf[80];
    if (b->interactive && b->region >= 0)
        snprintf(buf, sizeof buf, "BOUNTY  %s", REGION_NAME[b->region]);
    else snprintf(buf, sizeof buf, "QUEST LOG");
    add_line(-1, buf);

    BountyStory st;
    bounty_story(page, &st);
    snprintf(buf, sizeof buf, "Sages %d/%d  Tears %d/%d  Bosses %d/%d",
             st.sages, BOUNTY_SAGES, st.tears, BOUNTY_TEARS, st.bosses, BOUNTY_BOSSES);
    add_line(-1, buf);
    snprintf(buf, sizeof buf, "Met %s", st.sages_met);
    add_line(-1, buf);
    snprintf(buf, sizeof buf, "Boss %s", st.bosses_down);
    add_line(-1, buf);

    if (b->region >= 0) {
        add_line(-1, "Contracts");
        for (int id = 0; id < BOUNTY_N; id++) {
            if (DEFS[id].region != b->region) continue;
            contract_text(b, id, buf, sizeof buf);
            add_line(b->state[id] == BQ_DONE ? -1 : id, buf);
        }
    }
    add_line(-1, "Active");
    int any = 0;
    for (int s = 0; s < BOUNTY_ACTIVE_MAX; s++) {
        int id = b->active[s];
        if (id < 0 || listed(id)) continue;
        contract_text(b, id, buf, sizeof buf);
        add_line(id, buf);
        any = 1;
    }
    if (!any) add_line(-1, "  (none)");

    int done = 0;
    for (int id = 0; id < BOUNTY_N; id++) if (b->state[id] == BQ_DONE) done++;
    snprintf(buf, sizeof buf, "Done %d", done);
    add_line(-1, buf);
    int shown = 0;
    for (int id = 0; id < BOUNTY_N && shown < 4; id++) {
        if (b->state[id] != BQ_DONE) continue;
        snprintf(buf, sizeof buf, "  %s", DEFS[id].title);
        add_line(-1, buf);
        shown++;
    }
    if (b->interactive) add_line(-1, "Up Down  Enter accepts");
    else add_line(-1, "Read only");
}

int bounty_line_count(const Bounty *b, const uint8_t page[256])
{
    rebuild(b, page);
    return g_nlines;
}
int bounty_line(const Bounty *b, const uint8_t page[256], int i, char *out, int n, int *id)
{
    rebuild(b, page);
    if (i < 0 || i >= g_nlines) return 0;
    if (out && n > 0) snprintf(out, (size_t)n, "%s", g_lines[i].text);
    if (id) *id = g_lines[i].id;
    return 1;
}

static int cursor_ok(const Bounty *b, const uint8_t page[256], int id)
{
    if (id < 0) return 0;
    rebuild(b, page);
    for (int i = 0; i < g_nlines; i++) if (g_lines[i].id == id) return 1;
    return 0;
}
static void clamp_cursor(Bounty *b)
{
    rebuild(b, NULL);
    if (cursor_ok(b, NULL, b->cursor)) return;
    b->cursor = -1;
    for (int i = 0; i < g_nlines; i++)
        if (g_lines[i].id >= 0) { b->cursor = g_lines[i].id; return; }
}
void bounty_set_open(Bounty *b, int open, int interactive, int region)
{
    if (!b) return;
    b->open = open ? 1 : 0;
    b->interactive = (open && interactive) ? 1 : 0;
    if (region >= 0 && region < BOUNTY_REGIONS) b->region = region;
    if (!b->open) b->interactive = 0;
    if (b->open) clamp_cursor(b);
}
void bounty_move(Bounty *b, int dir)
{
    if (!b || !b->open || !dir) return;
    rebuild(b, NULL);
    int ids[LINE_N], n = 0, at = -1;
    for (int i = 0; i < g_nlines; i++) {
        if (g_lines[i].id < 0) continue;
        if (g_lines[i].id == b->cursor) at = n;
        ids[n++] = g_lines[i].id;
    }
    if (!n) { b->cursor = -1; return; }
    if (at < 0) at = 0;
    else at = (at + (dir > 0 ? 1 : -1) + n) % n;
    b->cursor = ids[at];
}
int bounty_cursor_use(Bounty *b, Game *g)
{
    if (!b || !b->enabled || !b->open || b->cursor < 0) return -1;
    if (!b->interactive) {
        toast(b, "Turn in at a town board");
        return -1;
    }
    int id = b->cursor;
    int rc;
    if (b->state[id] == BQ_OFFERED) rc = bounty_accept(b, id);
    else if (b->state[id] == BQ_READY) rc = bounty_turn_in(b, id, g);
    else { toast(b, "Still in progress"); return -1; }
    if (rc == 0) clamp_cursor(b);
    return rc;
}

/* ---------------------------------------------------------------- side file */

const char *bounty_side_path(const Bounty *b) { return b ? b->path : ""; }

void bounty_side_init(Bounty *b, const char *ini_path)
{
    if (!b) return;
    int en = b->enabled;
    bounty_init(b);
    b->enabled = en;
    if (!ini_path || !ini_path[0]) {
        snprintf(b->path, sizeof b->path, "zeliard-bounties.dat");
        return;
    }
    snprintf(b->path, sizeof b->path, "%s", ini_path);
    char *slash = strrchr(b->path, '/');
#ifdef _WIN32
    char *bslash = strrchr(b->path, '\\');
    if (bslash > slash) slash = bslash;
#endif
    if (!slash) {
        snprintf(b->path, sizeof b->path, "zeliard-bounties.dat");
        return;
    }
    size_t used = (size_t)(slash + 1 - b->path);
    snprintf(slash + 1, sizeof b->path - used, "zeliard-bounties.dat");
}

static void rebuild_slots(Bounty *b)
{
    for (int i = 0; i < BOUNTY_ACTIVE_MAX; i++) b->active[i] = -1;
    int n = 0;
    for (int id = 0; id < BOUNTY_N; id++) {
        if (b->state[id] != BQ_ACTIVE && b->state[id] != BQ_READY) continue;
        if (n < BOUNTY_ACTIVE_MAX) b->active[n++] = id;
        else { b->state[id] = BQ_OFFERED; b->progress[id] = 0; }
    }
}

int bounty_side_load(Bounty *b)
{
    if (!b || !b->path[0]) return -1;
    FILE *f = fopen(b->path, "r");
    if (!f) return 0;
    char line[128];
    if (!fgets(line, sizeof line, f) || strncmp(line, "ZELBTY1", 7) != 0) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof line, f)) {
        int id, st, prog, kind, left;
        if (sscanf(line, "q %d %d %d", &id, &st, &prog) == 3) {
            if (id < 0 || id >= BOUNTY_N) continue;
            if (st < BQ_OFFERED || st > BQ_DONE) continue;
            if (prog < 0) prog = 0;
            if (prog > DEFS[id].goal) prog = DEFS[id].goal;
            b->state[id] = (uint8_t)st;
            b->progress[id] = (uint16_t)prog;
        } else if (sscanf(line, "bless %d %d", &kind, &left) == 2) {
            if ((kind == BQ_PAY_MIGHT || kind == BQ_PAY_REGEN) && left > 0) {
                b->bless = kind;
                b->bless_left = left;
            }
        }
    }
    fclose(f);
    rebuild_slots(b);
    b->dirty = 0;
    return 0;
}

int bounty_side_save(Bounty *b)
{
    if (!b || !b->path[0]) return -1;
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", b->path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "ZELBTY1\n");
    fprintf(f, "# zeliard bounty side file — not a NAME.USR save\n");
    for (int id = 0; id < BOUNTY_N; id++)
        if (b->state[id] != BQ_OFFERED)
            fprintf(f, "q %d %u %u\n", id, b->state[id], b->progress[id]);
    if (b->bless && b->bless_left > 0)
        fprintf(f, "bless %d %d\n", b->bless, b->bless_left);
    if (fclose(f)) { remove(tmp); return -1; }
    if (rename(tmp, b->path)) { remove(tmp); return -1; }
    b->dirty = 0;
    return 0;
}

/* ---------------------------------------------------------------- paint */

static const uint8_t *glyph_rows(unsigned ch)
{
    static const uint8_t DIGIT[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    };
    static const uint8_t UPPER[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x01,0x01,0x01,0x01,0x11,0x11,0x0E},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    };
    static const uint8_t LOWER[26][7] = {
        {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E},
        {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F},
        {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, {0x06,0x08,0x08,0x1E,0x08,0x08,0x08},
        {0x00,0x00,0x0F,0x11,0x0F,0x01,0x0E}, {0x10,0x10,0x16,0x19,0x11,0x11,0x11},
        {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, {0x02,0x00,0x06,0x02,0x02,0x12,0x0C},
        {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},
        {0x00,0x00,0x1A,0x15,0x15,0x11,0x11}, {0x00,0x00,0x16,0x19,0x11,0x11,0x11},
        {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10},
        {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01}, {0x00,0x00,0x16,0x19,0x10,0x10,0x10},
        {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, {0x08,0x08,0x1E,0x08,0x08,0x09,0x06},
        {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, {0x00,0x00,0x11,0x11,0x11,0x0A,0x04},
        {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11},
        {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F},
    };
    static const uint8_t SLASH[7] = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
    static const uint8_t COLON[7] = {0x00,0x04,0x04,0x00,0x04,0x04,0x00};
    static const uint8_t PLUS[7]  = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const uint8_t MINUS[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t DOT[7]   = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const uint8_t COMMA[7] = {0x00,0x00,0x00,0x00,0x06,0x04,0x08};
    static const uint8_t APOS[7]  = {0x06,0x04,0x08,0x00,0x00,0x00,0x00};
    static const uint8_t LP[7]    = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t RP[7]    = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
    static const uint8_t BOX[7]   = {0x1F,0x11,0x11,0x11,0x11,0x11,0x1F};
    if (ch >= '0' && ch <= '9') return DIGIT[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return UPPER[ch - 'A'];
    if (ch >= 'a' && ch <= 'z') return LOWER[ch - 'a'];
    switch (ch) {
    case '/': return SLASH; case ':': return COLON; case '+': return PLUS;
    case '-': return MINUS; case '.': return DOT;   case ',': return COMMA;
    case '\'': return APOS; case '(': return LP;    case ')': return RP;
    default: return BOX;
    }
}

static void blend(uint8_t *p, int r, int g, int b, int a)
{
    if (a >= 255) { p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b; return; }
    if (a <= 0) return;
    p[0] = (uint8_t)((p[0] * (255 - a) + r * a) / 255);
    p[1] = (uint8_t)((p[1] * (255 - a) + g * a) / 255);
    p[2] = (uint8_t)((p[2] * (255 - a) + b * a) / 255);
}
static void fill_rect(uint8_t *px, int w, int h, int x, int y, int rw, int rh,
                      int r, int g, int b, int a)
{
    if (rw <= 0 || rh <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + rw, y1 = y + rh;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++)
            blend(px + ((size_t)yy * (size_t)w + xx) * 3, r, g, b, a);
}
static void fill_clip(uint8_t *px, int w, int h, int cx, int cy, int cw, int ch,
                      int x, int y, int rw, int rh, int r, int g, int b, int a)
{
    int x0 = x < cx ? cx : x;
    int y0 = y < cy ? cy : y;
    int x1 = x + rw, y1 = y + rh;
    if (x1 > cx + cw) x1 = cx + cw;
    if (y1 > cy + ch) y1 = cy + ch;
    fill_rect(px, w, h, x0, y0, x1 - x0, y1 - y0, r, g, b, a);
}
static int draw_text(uint8_t *px, int w, int h, int scale,
                    int cx, int cy, int cw, int ch,
                    int sx, int sy, const char *s, int r, int g, int b)
{
    if (scale < 1) scale = 1;
    int x = sx;
    for (; s && *s; s++) {
        if (*s == ' ') { x += 4 * scale; continue; }
        const uint8_t *rows = glyph_rows((unsigned char)*s);
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if ((rows[row] >> (4 - col)) & 1)
                    fill_clip(px, w, h, cx, cy, cw, ch,
                              x + col * scale, sy + row * scale, scale, scale, r, g, b, 255);
        x += 6 * scale;
    }
    return x - sx;
}
static int text_width(const char *s, int scale)
{
    if (scale < 1) scale = 1;
    int n = 0;
    for (; s && *s; s++) n += (*s == ' ') ? 4 * scale : 6 * scale;
    return n;
}

static void paint_banner(uint8_t *px, int w, int h, int scale,
                         int cx, int cy, int cw, int ch, int y, const char *s)
{
    if (!s || !s[0]) return;
    int tw = text_width(s, scale) + 8 * scale;
    int th = 11 * scale;
    int tx = cx + 4 * scale;
    if (tw > cw - 8 * scale) tw = cw - 8 * scale;
    if (y < cy) y = cy;
    if (y + th > cy + ch) return;
    fill_clip(px, w, h, cx, cy, cw, ch, tx, y, tw, th, 16, 22, 36, 230);
    fill_clip(px, w, h, cx, cy, cw, ch, tx, y, tw, scale, 196, 164, 90, 255);
    draw_text(px, w, h, scale, cx, cy, cw, ch, tx + 4 * scale, y + 2 * scale, s, 236, 228, 196);
}

const uint8_t *bounty_paint(const uint8_t *rgb, int w, int h, const BountyView *v)
{
    if (!rgb || !v || !v->b || !v->b->enabled || w <= 0 || h <= 0) return rgb;
    int board = v->board && v->b->open;
    int toast = v->toast && v->b->toast_left > 0 && v->b->toast[0] && !board;
    int hint = v->hint && !board && !toast;
    if (!board && !toast && !hint) return rgb;

    int cx, cy, cw, ch;
    present_overlay_safe(w, h, &cx, &cy, &cw, &ch);
    if (cw < 16 || ch < 16) return rgb;

    size_t n = (size_t)w * (size_t)h * 3;
    static uint8_t *buf;
    static size_t cap;
    if (n > cap) {
        uint8_t *p = (uint8_t *)realloc(buf, n);
        if (!p) return rgb;
        buf = p;
        cap = n;
    }
    memcpy(buf, rgb, n);
    int scale = v->scale > 0 ? v->scale : 1;

    if (toast) paint_banner(buf, w, h, scale, cx, cy, cw, ch, cy + 3 * scale, v->b->toast);
    if (hint) {
        char line[64];
        snprintf(line, sizeof line, "%s  Bounty Board", v->key_name && v->key_name[0] ? v->key_name : "B");
        int hud = (PRESENT_ZOOM_REF_H - 158) * h / PRESENT_ZOOM_REF_H;
        int y = cy + ch - hud - 12 * scale;
        paint_banner(buf, w, h, scale, cx, cy, cw, ch, y, line);
    }
    if (!board) return buf;

    int m = 2 * scale;
    fill_clip(buf, w, h, cx, cy, cw, ch, cx + m, cy + m, cw - 2 * m, ch - 2 * m, 12, 16, 28, 236);
    fill_clip(buf, w, h, cx, cy, cw, ch, cx + m, cy + m, cw - 2 * m, scale, 196, 164, 90, 255);
    fill_clip(buf, w, h, cx, cy, cw, ch, cx + m, cy + ch - m - scale, cw - 2 * m, scale, 196, 164, 90, 255);
    fill_clip(buf, w, h, cx, cy, cw, ch, cx + m, cy + m, scale, ch - 2 * m, 196, 164, 90, 255);
    fill_clip(buf, w, h, cx, cy, cw, ch, cx + cw - m - scale, cy + m, scale, ch - 2 * m, 196, 164, 90, 255);

    rebuild(v->b, v->page);
    int y = cy + 6 * scale;
    int y1 = cy + ch - 6 * scale;
    int step = 8 * scale;
    for (int i = 0; i < g_nlines && y + 7 * scale <= y1; i++) {
        int sel = g_lines[i].id >= 0 && g_lines[i].id == v->b->cursor;
        const char *tx = g_lines[i].text;
        int head = g_lines[i].id < 0 &&
                   (!strncmp(tx, "BOUNTY", 6) || !strncmp(tx, "QUEST", 5) ||
                    !strcmp(tx, "Contracts") || !strcmp(tx, "Active") ||
                    !strncmp(tx, "Done", 4));
        if (sel)
            fill_clip(buf, w, h, cx, cy, cw, ch, cx + 4 * scale, y - scale,
                      cw - 8 * scale, step, 36, 44, 72, 255);
        int r = 220, g = 226, b = 232;
        if (sel) { r = 255; g = 236; b = 180; }
        else if (head && g_lines[i].id < 0) { r = 232; g = 206; b = 130; }
        else if (g_lines[i].text[0] == '!') { r = 140; g = 214; b = 150; }
        draw_text(buf, w, h, scale, cx, cy, cw, ch, cx + 6 * scale, y, g_lines[i].text, r, g, b);
        y += step;
    }
    if (v->b->cursor >= 0 && v->b->cursor < BOUNTY_N && y + 7 * scale <= y1) {
        draw_text(buf, w, h, scale, cx, cy, cw, ch, cx + 6 * scale, y,
                  DEFS[v->b->cursor].detail, 168, 186, 204);
    }
    (void)v->key_name;
    return buf;
}
