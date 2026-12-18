/* charms.h — three accessory slots, monster materials and town crafting.
 * Off unless charms_bind saw a state with charms_set_active(1). Drops are
 * decided from the frame count, never from krn_random, so the original
 * coin table keeps its draw. */
#ifndef ZEL_CHARMS_H
#define ZEL_CHARMS_H
#include <stdint.h>
#include <stdio.h>

struct Game;
struct RpgCanvas;

#define CHARM_SLOTS 3
#define CHARM_COUNT 14
#define MAT_COUNT   10

enum {
    MAT_SLIME = 0,
    MAT_WING,
    MAT_SHARD,
    MAT_FANG,
    MAT_FROST,
    MAT_EMBER,
    MAT_SILK,
    MAT_SCALE,
    MAT_SPIRIT,
    MAT_HEART
};

enum {
    CHARM_VAMPIRE = 1,
    CHARM_SAGE,
    CHARM_WARD,
    CHARM_HAWK,
    CHARM_BOSS,
    CHARM_MISER,
    CHARM_EMBER,
    CHARM_FROST,
    CHARM_RUNNER,
    CHARM_MEDIC,
    CHARM_IRON,
    CHARM_MAGNET,
    CHARM_EXEC,
    CHARM_CONDUIT
};

typedef struct CharmsState {
    int      active;
    uint8_t  slot[CHARM_SLOTS];          /* 0 empty, else CHARM_* */
    uint8_t  owned[CHARM_COUNT + 1];     /* 0 none, 1 crafted, 2 upgraded */
    uint16_t mat[MAT_COUNT];
    uint8_t  cursor;
    int      dirty;
    char     note[80];
} CharmsState;

void charms_set_active(CharmsState *s, int on);
void charms_bind(CharmsState *s);
int  charms_active(void);

const char *charms_name(int id);
const char *charms_blurb(int id);
const char *mat_name(int id);
int         charms_wearing(int id);              /* 1 if a slot holds id */
int         charms_worn_rank(int id);            /* 0, or 1/2 of the equipped copy */
int         charms_rank(const CharmsState *s, int id);

/* salt % 100 against 40, or 70 when lucky. -1 when this foe drops nothing. */
int  charms_roll_material(int cavern, int cls, unsigned salt, int lucky);
void charms_on_kill(const struct Game *g, int cavern, int cls);
void charms_on_boss(const struct Game *g);

unsigned charms_outgoing(const struct Game *g, unsigned src, unsigned d);
unsigned charms_mitigate(const struct Game *g, unsigned dmg);
void     charms_on_dealt(struct Game *g, unsigned dmg, unsigned src);
int      charms_magnet_extra(void);
int      charms_regen_extra(void);
int      charms_exec_limit(void);                /* 0, or 24 when the ring is worn */

int  charms_craft(CharmsState *s, struct Game *g, int id, int in_town);
int  charms_upgrade(CharmsState *s, struct Game *g, int id, int in_town);
int  charms_equip(CharmsState *s, int slot, int id);
int  charms_unequip(CharmsState *s, int slot);
int  charms_first_empty(const CharmsState *s);
int  charms_slot_of(const CharmsState *s, int id);

int  charms_side_used(const CharmsState *s);
int  charms_side_parse(CharmsState *s, const char *line);
void charms_side_write(FILE *f, const CharmsState *s);

void charms_paint(const struct RpgCanvas *c, const CharmsState *s, const struct Game *g, int skills_on);

#endif
