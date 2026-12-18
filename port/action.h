/* action.h — opt-in action combat and movement (docs/ACTION_COMBAT.md).
 *
 * Everything here is off until action_apply_config() sees action_combat=on
 * (or an individual override) and the run is not headless.  While off, every
 * function is a no-op: it does not read or write Game, so the original
 * physics, the selftest hash and the unit tests stay as they are.
 *
 * State lives in this module, not in Game and not in the 256-byte NAME.USR. */
#ifndef ZEL_ACTION_H
#define ZEL_ACTION_H
#include <stdint.h>
#include "physics.h"

struct Config;

#define ACTION_STAMINA_MAX    100
#define ACTION_REGEN_DELAY    8     /* logic ticks after a spend before regen */
#define ACTION_REGEN_STEP     8
#define ACTION_ROLL_COST      34
#define ACTION_ROLL_TICKS     5     /* ~4 tiles of movement, within 4..6 ticks */
#define ACTION_ROLL_TILES     4
#define ACTION_ROLL_COOLDOWN  10
#define ACTION_TAP_WINDOW     6     /* double-tap Left/Right, about half a second */
#define ACTION_PARRY_COST     16
#define ACTION_PARRY_WINDOW   3
#define ACTION_PARRY_RECOVER  6
#define ACTION_PARRY_REFUND   24    /* replaces the cost and adds a little back */
#define ACTION_GUARD_COST     6
#define ACTION_CHARGE_COST    40
#define ACTION_CHARGE_HOLD    5     /* held attack frames before a release is a charge */
#define ACTION_COMBO_WINDOW   10

enum {
    ACTION_KIND_NONE = 0,
    ACTION_KIND_UP,
    ACTION_KIND_PLUNGE,
    ACTION_KIND_CHARGE,
    ACTION_KIND_COMBO
};

void action_reset(void);
/* `headless` forces every switch off so --screenshot, --trace and the
 * selftest cannot pick up an ini the player left on. */
void action_apply_config(const struct Config *cfg, int headless);
int  action_enabled(void);

/* Edges from the shell.  Ignored while the feature is off. */
void action_set_buttons(int roll_held, int roll_edge, int parry_edge);

/* Once per logic step, before sword input.  No-op while off. */
void action_begin_step(struct Game *g);
/* 1 = this module owns the sword press (styles on, or a roll is in progress). */
int  action_sword_input(struct Game *g);
void action_after_blade(struct Game *g);

/* 1 = a roll is moving the hero this step; hero_input should not also walk. */
int  action_roll_control(struct Game *g);
/* While the crouch upgrade is on, Down keeps the crouch even with Left/Right,
 * so a crawl can start.  No-op while that switch is off. */
void action_hold_crouch(struct Game *g);
/* Crouch-upgrade crawl.  No-op while that switch is off, so a crouch still
 * refuses to walk as the original does. */
void action_crawl(struct Game *g, int left);

int  action_phasing(const struct Game *g);     /* roll i-frames: sprites do not block */
int  action_iframes(const struct Game *g);     /* contact and shots deal no damage */
int  action_parry_contact(struct Game *g);     /* 1 = this contact was parried */
int  action_parry_shot(struct Game *g, Shot *s);
/* Crouch-guard.  Returns `dmg` unchanged when the stance is off. */
unsigned action_guard_damage(struct Game *g, unsigned dmg);
uint8_t  action_adjust_damage(const struct Game *g, const MapObj *o, uint8_t dmg);

typedef struct ActionHud {
    int x, y, w, h;          /* source pixels, inside the zoom=1 crop */
    int fill;                /* 0..100 */
    int pips;                /* combo step 0..3 */
    int flash;
    uint8_t fr, fg, fb;
    uint8_t br, bg, bb;
} ActionHud;

/* The bar is drawn only during cavern or town play (scene 1 or 2).  Intro,
 * the title and every other picture hide it.  action_reset clears the scene. */
void action_hud_set_scene(int scene);
/* 0 when the bar is hidden.  Coordinates are the meter inside the classic
 * dashboard band, in a picture of size sw x sh (taller once that band is on). */
int action_hud_query(ActionHud *out, int sw, int sh);
/* Draw the bar on a copy.  Returns `rgb` itself when there is nothing to add,
 * so a disabled run does not touch the picture. */
const uint8_t *action_paint(const uint8_t *rgb, int w, int h, int scale);

int action_stamina(void);
int action_roll_active(void);
int action_parry_open(void);
int action_combo(void);
int action_attack_kind(void);

#endif
