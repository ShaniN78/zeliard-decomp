/* bounty.h — town bounty board and side quests.
 *
 * Opt-in (town_bounties=on, default off). Contracts, progress and blessings
 * live in zeliard-bounties.dat beside zeliard.ini. This module never writes
 * the 256-byte NAME.USR record. Story lines are read from the live player
 * page (sages, tears, boss flags) and are not stored here.
 *
 * With the feature off, every hook is a no-op and bounty_paint returns the
 * caller's buffer unchanged, so headless screenshots, traces and the
 * selftest hash stay as they were. */
#ifndef ZEL_BOUNTY_H
#define ZEL_BOUNTY_H
#include <stdint.h>
#include <stddef.h>

struct Game;

#define BOUNTY_N          32
#define BOUNTY_REGIONS     8
#define BOUNTY_ACTIVE_MAX  3
#define BOUNTY_SAGES       8
#define BOUNTY_TEARS       9
#define BOUNTY_BOSSES      9

enum {
    BQ_HUNT = 1,
    BQ_ELITE,
    BQ_RELIC_GOLD,
    BQ_RELIC_ALMAS,
    BQ_RELIC_COL,
    BQ_SURV_KILLS,
    BQ_SURV_VISIT
};

enum {
    BQ_OFFERED = 0,
    BQ_ACTIVE,
    BQ_READY,
    BQ_DONE
};

enum {
    BQ_PAY_GOLD = 1,
    BQ_PAY_ALMAS,
    BQ_PAY_POTION,
    BQ_PAY_MIGHT,
    BQ_PAY_REGEN
};

typedef struct BountyDef {
    int region;                 /* 0 Muralla .. 7 Pureza */
    int cavern;                 /* 1..8 */
    int kind;                   /* BQ_* */
    int arg;                    /* hunt class (-1 = any), or boss ai index */
    int goal;
    int pay;                    /* BQ_PAY_* */
    int pay_n;
    const char *title;
    const char *detail;
} BountyDef;

typedef struct Bounty {
    int      enabled;
    int      open;
    int      interactive;       /* town board: accept and turn in */
    int      region;            /* board region, -1 when the log has none */
    int      cursor;            /* contract id, or -1 */
    int      in_town;
    int      town_index;
    uint8_t  state[BOUNTY_N];
    uint16_t progress[BOUNTY_N];
    int      active[BOUNTY_ACTIVE_MAX];
    int      run_on;
    int      run_cav;
    int      run_dead;
    unsigned run_gold;
    unsigned run_almas;
    int      saw_boss;
    int      saw_dead;
    int      bless;             /* BQ_PAY_MIGHT / BQ_PAY_REGEN, or 0 */
    int      bless_left;
    int      regen_div;
    int      toast_left;
    char     toast[80];
    int      dirty;
    char     path[1024];
} Bounty;

typedef struct BountyStory {
    int  sages, tears, bosses;
    char sages_met[80];
    char bosses_down[96];
} BountyStory;

typedef struct BountyView {
    const Bounty *b;
    const uint8_t *page;        /* 256-byte player page, or NULL */
    int scale;
    int board;
    int hint;
    int toast;
    const char *key_name;       /* "B", or the rebound label */
} BountyView;

void bounty_init(Bounty *b);
void bounty_set_enabled(Bounty *b, int on);

void bounty_bind(Bounty *b);            /* NULL unbinds; hooks no-op */
void bounty_hook_town(int town_index);
void bounty_hook_kill(int cavern, int cls);
int  bounty_hook_might(void);

int  bounty_count(void);
const BountyDef *bounty_def(int id);
int  bounty_find(int region, int kind);

int  bounty_region_for_town(int town_index);
int  bounty_region_for_cavern(int cavern);
const char *bounty_region_name(int region);
const char *bounty_town_name(int town_index);

int  bounty_state(const Bounty *b, int id);
int  bounty_progress(const Bounty *b, int id);
int  bounty_active_count(const Bounty *b);

/* 0 accepted. -1 three already active, -2 bad id, -3 not offered, -4 off. */
int  bounty_accept(Bounty *b, int id);
/* 0 paid and closed. -1 not ready, -2 bad id, -3 off, -4 needs a player. */
int  bounty_turn_in(Bounty *b, int id, struct Game *g);

void bounty_note_kill(Bounty *b, int cavern, int cls);
void bounty_note_boss(Bounty *b, int ai);
void bounty_note_death(Bounty *b);
void bounty_begin_run(Bounty *b, int cavern, unsigned gold, unsigned almas);
void bounty_note_run(Bounty *b, int cavern, unsigned gold, unsigned almas, int col);
void bounty_end_run(Bounty *b);
void bounty_observe_cave(Bounty *b, int cavern, int ai, int boss_up, int dead,
                         unsigned gold, unsigned almas, int col);

void bounty_tick(Bounty *b);
int  bounty_regen_due(Bounty *b);
int  bounty_bless_kind(const Bounty *b);
int  bounty_bless_left(const Bounty *b);
const char *bounty_toast(const Bounty *b);

void bounty_story(const uint8_t page[256], BountyStory *out);

void bounty_set_open(Bounty *b, int open, int interactive, int region);
void bounty_move(Bounty *b, int dir);
int  bounty_cursor_use(Bounty *b, struct Game *g);

int  bounty_line_count(const Bounty *b, const uint8_t page[256]);
/* Writes the line. *id is the contract id, or -1. Returns 0 past the end. */
int  bounty_line(const Bounty *b, const uint8_t page[256], int i,
                 char *out, int n, int *id);

void bounty_side_init(Bounty *b, const char *ini_path);
int  bounty_side_load(Bounty *b);
int  bounty_side_save(Bounty *b);
const char *bounty_side_path(const Bounty *b);

/* Draw inside the zoom crop (present_overlay_safe). Returns `rgb` when
 * there is nothing to add. */
const uint8_t *bounty_paint(const uint8_t *rgb, int w, int h, const BountyView *v);

#endif
