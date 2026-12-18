/* skills.h — opt-in attributes and the skill tree (rpg_skills=on).
 *
 * Points live in zeliard-rpg.dat. Nothing here runs unless skills_bind saw a
 * state with skills_set_active(1). Headless runs never do that, so the hit
 * formulas, the RNG and NAME.USR stay as they were. */
#ifndef ZEL_SKILLS_H
#define ZEL_SKILLS_H
#include <stdint.h>
#include <stdio.h>
#include "map.h"

struct Game;
struct RpgCanvas;

#define SKILL_ATTRS 4
#define SKILL_VITALITY 0
#define SKILL_STRENGTH 1
#define SKILL_ARCANA   2
#define SKILL_AGILITY  3
#define SKILL_ATTR_CAP 12

#define SKILL_COUNT 14
enum {
    SK_SPELLBLADE = 0,
    SK_FLANK,
    SK_RIPOSTE,
    SK_SECOND_WIND,
    SK_MAGNET,
    SK_CONDUIT,
    SK_TREASURE,
    SK_IRON_SKIN,
    SK_SWIFT,
    SK_FOCUSED,
    SK_MEDIC,
    SK_EXECUTIONER,
    SK_BULWARK,
    SK_BLOOD
};

enum {
    RPG_CMD_TAB0 = 1,
    RPG_CMD_TAB1,
    RPG_CMD_TAB2,
    RPG_CMD_LEFT,
    RPG_CMD_RIGHT,
    RPG_CMD_UP,
    RPG_CMD_DOWN,
    RPG_CMD_OK,
    RPG_CMD_RESPEC,
    RPG_CMD_UPGRADE
};

typedef struct SkillsState {
    int      active;
    uint8_t  attr[SKILL_ATTRS];
    uint16_t attr_unspent;
    uint16_t skill_unspent;
    uint16_t banked;                 /* sage levels already turned into points */
    uint8_t  learned[SKILL_COUNT];
    uint8_t  spellblade;             /* armed by a cast, spent on the next sword hit */
    uint8_t  riposte;                /* armed by a block */
    uint8_t  wind_used;
    uint8_t  place;                  /* cur_map the wind was last reset for */
    uint16_t casts;                  /* arcana refund counter; not written out */
    uint16_t pulse;                  /* side-file save cadence; not written out */
    uint8_t  cursor;
    int      dirty;
    char     note[80];
} SkillsState;

struct CharmsState;

void skills_set_active(SkillsState *s, int on);
void skills_bind(SkillsState *s);          /* NULL unbinds; every query is a no-op */
int  skills_active(void);

/* One attribute point and one skill point per sage level of [8D] past banked.
 * The first sync on an old save grants the levels already earned. */
void skills_sync_level(SkillsState *s, int level);

int  skills_spend_attr(SkillsState *s, int attr);   /* 1 spent, 0 refused */
int  skills_learn(SkillsState *s, int id);
/* In town, 100 almas or else 500 gold. Refunds every spent point. 1 on success. */
int  skills_respec(SkillsState *s, struct Game *g, int in_town);

const char *skills_attr_name(int attr);
const char *skills_name(int id);
const char *skills_blurb(int id);
int         skills_cost(int id);
int         skills_known(int id);

unsigned skills_hp_cap(const struct Game *g);       /* max_hp when inactive */
unsigned skills_regen_bonus(void);                  /* extra HP on the 16-frame tick */
int      skills_rules_on(void);                     /* skills or charms are live */
uint8_t  skills_scale_src(const struct Game *g, unsigned src, uint8_t dmg);
unsigned skills_adjust_hit(const struct Game *g, const MapObj *foe, unsigned src, unsigned dmg);
unsigned skills_mitigate(const struct Game *g, unsigned dmg);
unsigned skills_shield_loss(const struct Game *g, unsigned dmg);
void     skills_note_guard(const struct Game *g);
void     skills_note_place(unsigned map_id);
int      skills_second_wind(struct Game *g);        /* 1 if a lethal hit was survived */
int      skills_after_cast(struct Game *g);         /* 1 if the charge just spent is free */
void     skills_on_dealt(struct Game *g, unsigned dmg, unsigned src);
void     skills_on_sword_kill(struct Game *g);
void     skills_regen_magic(struct Game *g);
int      skills_magnet_pad(void);
int      skills_bias_drop(int roll);                /* treasure hunter; identity otherwise */
int      skills_lucky_drops(void);
unsigned skills_bonus_purse(unsigned n);            /* almas or gold; identity when off */
int      skills_wants_extra_step(const struct Game *g);
int      skills_extra_step(const struct Game *g);
int      skills_hasten_swing(const struct Game *g);
void     skills_zoom_box(int bw, int bh, int *x, int *y, int *w, int *h);

int  skills_side_used(const SkillsState *s);
int  skills_side_parse(SkillsState *s, const char *line);
void skills_side_write(FILE *f, const SkillsState *s);

/* 0 ignored, 1 the page moved, 2 a point or a charm changed and should be saved. */
int  build_page_command(SkillsState *sk, struct CharmsState *ch, struct Game *g,
                        int *tab, int cmd, int skills_on, int charms_on, int in_town);

void skills_paint(const struct RpgCanvas *c, const SkillsState *s, const struct Game *g, int charms_on);

#endif
