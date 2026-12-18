/* monsters_ext.h — opt-in tactical monsters, elemental statuses, remake difficulty.
 *
 * Every entry point is a no-op while its toggle is off, which is the default
 * (and the forced state of a headless run that did not pass the matching
 * flag).  The original encounter list, damage formulas, boss HP and the
 * 256-byte NAME.USR record are unchanged in that state.  Discovered
 * weaknesses, when elemental_status is on, go in zeliard-bestiary.dat beside
 * zeliard.ini, never in the save page.
 *
 * HD drop-in keys (hd/ or mods/), kind HD_EXTRA:
 *   monster/arch/<1..5>.png     16 px archetype sprite (1 shield, 2 caster,
 *                               3 charger, 4 slime, 5 split child)
 *   monster/elite/<0>.png       16 px elite overlay
 *   monster/status/<1..4>.png   8 px status icon (1 burn, 2 freeze, 3 shock,
 *                               4 poison)
 *   monster/bolt/<1..5>.png     8 px elemental bolt (1 fire, 2 ice,
 *                               3 lightning, 4 poison, 5 water)
 * A missing PNG keeps the procedural tint, outline, aura and badge.
 */
#ifndef ZEL_MONSTERS_EXT_H
#define ZEL_MONSTERS_EXT_H
#include "physics.h"

#define MX_HD_ARCH   5
#define MX_HD_ELITE  6
#define MX_HD_STATUS 7
#define MX_HD_BOLT   8

enum {
    MX_ARCH_NONE = 0,
    MX_ARCH_SHIELD,
    MX_ARCH_CASTER,
    MX_ARCH_CHARGER,
    MX_ARCH_SLIME,
    MX_ARCH_SPLIT
};

enum {
    MX_ELEM_NONE = 0,
    MX_ELEM_FIRE,
    MX_ELEM_ICE,
    MX_ELEM_LIGHTNING,
    MX_ELEM_POISON,
    MX_ELEM_WATER
};

enum {
    MX_ST_BURN = 1,
    MX_ST_FREEZE,
    MX_ST_SHOCK,
    MX_ST_POISON
};

void monsters_ext_reset(void);
void monsters_ext_set_monsters(int on);
void monsters_ext_set_status(int on);
void monsters_ext_set_remake(int on);
int  monsters_ext_monsters_on(void);
int  monsters_ext_status_on(void);
int  monsters_ext_remake_on(void);

/* Side file for discovered weaknesses.  NULL path uses zeliard-bestiary.dat. */
void monsters_ext_bind_side(const char *ini_path);
int  monsters_ext_known(int cavern, int cls, int element, int weak);

/* Map load / respawn.  No-ops (aside from clearing private tables) when off. */
void monsters_ext_on_load(Game *g);
void monsters_ext_on_spawn(Game *g, MapObj *o);

/* 1 = this frame's original AI must not run (custom archetype, stun, freeze
 * tick, or a damage-over-time kill).  0 = the eai overlay runs as usual. */
int  monsters_ext_before_ai(Game *g, MapObj *o);
void monsters_ext_after_ai(Game *g, MapObj *o);

/* Once per enemies_update, including boss rooms. */
void monsters_ext_frame(Game *g);

/* Frontal horizontal slash into a shielded guard.  Plunge, upward slash,
 * magic and a hit from behind return 0. */
int  monsters_ext_sword_blocked(const Game *g, const MapObj *o);
void monsters_ext_clink(Game *g, const MapObj *o);

/* Last damage_for_source argument, so a boss hit can see the element. */
void monsters_ext_note_source(unsigned src);

/* Damage after weakness, resistance and shock.  `raw` when the feature is off. */
unsigned monsters_ext_adjust_damage(Game *g, MapObj *o, unsigned src, unsigned raw);
void     monsters_ext_on_hit(Game *g, MapObj *o, unsigned src, unsigned dealt);
void     monsters_ext_on_death(Game *g, MapObj *o);

unsigned monsters_ext_scale_contact(const Game *g, unsigned dmg);
unsigned monsters_ext_hero_incoming(Game *g, unsigned dmg);
int      monsters_ext_hero_halt(const Game *g);

/* script tag of an elemental bolt, or NULL.  arm_bolt is called only for a
 * projectile that is about to hurt Garland. */
const void *monsters_ext_bolt_tag(int element);
void        monsters_ext_arm_bolt(const void *script);

void monsters_ext_on_potion(Game *g, int potion_id);
void monsters_ext_on_heal(Game *g);

void monsters_ext_on_boss_init(Game *g);
void monsters_ext_boss_tick(Game *g);
unsigned monsters_ext_boss_damage(Game *g, unsigned d);
int  monsters_ext_boss_phase(const Game *g);

/* HD note for a sprite whose top-left source pixel is (x, y).  No-op unless
 * a monster PNG was loaded. */
void monsters_ext_note_sprite(const Game *g, const MapObj *o, int x, int y);

/* Draw cues on a copy of `rgb`.  Returns `rgb` itself when there is nothing
 * to add.  The clip rectangle is the zoom=1 crop in pre-scale source pixels
 * (present_cue_rect); cues outside it are not drawn. */
const uint8_t *monsters_ext_paint(const uint8_t *rgb, int w, int h, int scale,
                                  const Game *g, int clip_x, int clip_y,
                                  int clip_w, int clip_h);

/* Test and tooling hooks.  set_role locks that slot so the hash will not
 * replace it.  roll is the deterministic archetype pick. */
void monsters_ext_set_role(int index, int arch, int elite, int element);
void monsters_ext_set_status_timer(int index, int status, int frames);
void monsters_ext_set_hero_status(int status, int frames);
int  monsters_ext_hero_status(int status);
int  monsters_ext_status_timer(int index, int status);
int  monsters_ext_roll(const Game *g, int index, int *arch, int *elite);
int  monsters_ext_state(int index);
int  monsters_ext_elite_rate(void);

#endif
