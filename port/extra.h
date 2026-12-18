/* extra.h — spells and weapons beyond the original seven and six.
 *
 * The catalogue is data (port/extra.ini, and the same text compiled in as a
 * fallback).  Behaviours are the original ones: a bolt, the falling arc, the
 * rain, the spread, the screen burst, plus three remixes (a bolt that chains,
 * a bolt that steers, a cast that heals or wards).  Sprites are an existing
 * spell's cells.  Nothing here runs unless extra_set_enabled(1) was called,
 * which the windowed game does when extra_content is on or unset.  Headless
 * harnesses, --frame-selftest and the unit tests leave it off, so the original
 * formulas, shop lists and the 256-byte .usr stay byte-for-byte.
 *
 * Extra equipment does not fit in the original record.  player_save_usr writes
 * the last real sword, shield and spell into NAME.usr and the extra ids into
 * NAME.usr.extra beside it.  Loading with the feature off ignores the sidecar.
 */
#ifndef ZEL_EXTRA_H
#define ZEL_EXTRA_H
#include "physics.h"
#include <stdint.h>

#define EXTRA_HIT_SRC 10          /* hit-source nibble; bosses treat it as a spell */

void extra_reset(void);           /* built-in catalogue, feature off, no learned state */
int  extra_enabled(void);
void extra_set_enabled(int on);
/* Merge records.  An id that is already in the catalogue is replaced. */
int  extra_parse(const char *text);
int  extra_load_file(const char *path);   /* 0 if the file is missing */

int  extra_spell_known(int id);
const char *extra_spell_name(int id);
const char *extra_sword_name(int id, int line);    /* line 0 or 1; NULL if not extra */
int  extra_sword_base(int id);                     /* 0 if this is not an extra sword */
const char *extra_shield_name(int id, int line);
int  extra_spell_icon(int id);    /* 0..6, an original magic icon to stand in */
int  extra_sword_icon(int id);    /* 0..5 */
int  extra_shield_icon(int id);
int  extra_sword_section(int id); /* 0..2, or -1 when this is not an extra sword */
int  extra_magic_charges(const Game *g);
int  extra_charges_of(int spell_id);
int  extra_max_of(int spell_id);

void extra_magic_input(Game *g);
void extra_tick(Game *g);         /* ward clock and the sword-spark bolt; no-op if off */
int  extra_sprite_cells(const Game *g, const Magic *m, uint8_t out[4]);
int  extra_cells(int sprite, int dir, int anim, uint8_t out[4]);
int  extra_fx_copy(Magic *m, int *sprite);   /* 1 when a sword spark is in the air */

uint8_t extra_spell_hit_damage(void);        /* 0 when the feature is off */
uint8_t extra_sword_damage(const Game *g);   /* 0 when this sword is original */

void extra_sword_swing(Game *g);
void extra_on_sword_hit(Game *g);
unsigned extra_mitigate(const Game *g, unsigned dmg);

int  extra_refill_selected(Game *g);         /* 1 when the selected spell is extra */
int  extra_refund_one(Game *g);              /* 1 if one charge of an extra spell came back */
void extra_refill_all(Game *g);
int  extra_holy_water(Game *g);              /* 1 when the worn shield is extra */
void extra_on_level_up(Game *g);
void extra_note_magic(Game *g);
void extra_note_vanilla_sword(Game *g);
void extra_note_vanilla_shield(Game *g);

/* Shop rows.  Sword list values: 0..5 original, 16..31 extra swords
 * (16 = sword 7), 32.. extra spells.  Shield list values: 0..5 original,
 * 6.. extra shields (6 = shield 7).  The shield menu then adds 6, so the
 * first extra shield is menu id 12.  menu ids below 12 are never extra. */
void extra_append_gear(int shields, int town, const Game *g, uint8_t *list, int *n, int cap);
int  extra_is_spell_row(int zero_based);
int  extra_spell_id_from_row(int zero_based);   /* 0 when it is not a spell row */
const char *extra_menu_label(int menu_id);
const char *extra_menu_blurb(int menu_id);
int  extra_row_price(int shields, int town, int zero_based, uint32_t *price);
int  extra_equip_price(int shields, int town, int equip_id, uint32_t *price);
void extra_buy_sword(Game *g, int sword_id);
void extra_buy_shield(Game *g, int shield_id);
void extra_learn_id(Game *g, int spell_id);
int  extra_list_spells(const Game *g, uint8_t *dst, int n, int cap);

/* The 256-byte page is what the original game reads.  Scrub a *copy*. */
void extra_scrub_save(const Game *g, uint8_t page[256]);
int  extra_save_side(const Game *g, const char *dir, const char *base);
int  extra_load_side(Game *g, const char *dir, const char *base);

/* HD keys: kind HD_EXTRA, a = one of the values below, b = the item id.
 *   hd/extra/spell/8.png   icon, 16 px
 *   hd/extra/proj/8.png    projectile, 16 px (proj/0.png is the sword spark)
 *   hd/extra/sword/7.png   blade picture, 32 px
 *   hd/extra/shield/7.png  icon, 16 px */
#define EXTRA_HD_SPELL  1
#define EXTRA_HD_PROJ   2
#define EXTRA_HD_SWORD  3
#define EXTRA_HD_SHIELD 4
void extra_note_icon(int category, int id, int x, int y, int w, int h);

#endif
