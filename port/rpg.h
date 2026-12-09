/* rpg.h — phase 1 of the gradual RPG layer.
 *
 * The original grants levels only at a sage (kenjpro A28C / A2AC / A2B4).
 * This module reads that table and the player record.  It never writes the
 * record and never touches NAME.USR.  Kill counts and play time live in a
 * side file next to zeliard.ini.
 *
 * hud_exp and character_page default off.  With both off, rpg_paint returns
 * the caller's buffer unchanged and rpg_note_kill is a no-op, so the
 * selftest hash and the original framebuffer stay as they were. */
#ifndef ZEL_RPG_H
#define ZEL_RPG_H
#include <stdint.h>

struct Game;

#define RPG_CAVERNS 8
#define RPG_CLASSES 8

typedef struct RpgSide {
    int      track;                         /* 1 while character_page is on */
    uint32_t frames;
    uint64_t msec_x10;                      /* 16.9 ms * speed * 10 per logic frame */
    uint32_t kills[RPG_CAVERNS][RPG_CLASSES];
    char     path[1024];                    /* zeliard-rpg.dat, not a .usr */
    int      dirty;
} RpgSide;

typedef struct RpgView {
    int hud;                                /* draw the EXP chip */
    int page;                               /* draw the character page */
    int scale;                              /* output pixels per source pixel */
    const struct Game *g;
    const RpgSide *side;
} RpgView;

void rpg_bind(RpgSide *s);                  /* NULL unbinds; kill notes no-op */
void rpg_note_kill(int cavern, int cls);    /* cavern 1..8, class 0..7 */
void rpg_tick(RpgSide *s, int speed);       /* one logic frame at FF33 speed */

void rpg_side_init(RpgSide *s, const char *ini_path);
int  rpg_side_load(RpgSide *s);             /* 0 if missing or loaded; -1 on a bad read */
int  rpg_side_save(const RpgSide *s);

unsigned    rpg_exp_need(const struct Game *g);     /* EXP_NEXT[min(level,15)], kenjpro A28C */
int         rpg_shown_level(const struct Game *g);  /* [8D]+1, the sage's LEVEL box */
const char *rpg_next_sage(const struct Game *g);    /* first sage whose cap is above [8D] */
int         rpg_sage_ready(const struct Game *g);   /* exp >= that threshold and a sage can raise */
unsigned    rpg_attack(const struct Game *g);       /* sword slash, fight.bin 9851 */
int         rpg_touch_divisor(const struct Game *g);/* 1 unshielded, else the 75E2 divisor */
/* Names the character page prints.  Original gear uses the select.bin tables;
 * ids past those use port/extra.ini.  Empty strings when nothing is equipped. */
void        rpg_gear_text(const struct Game *g, char *sword, char *shield, char *magic, int n);

/* Draw on a copy.  Returns `rgb` itself when there is nothing to add. */
const uint8_t *rpg_paint(const uint8_t *rgb, int w, int h, const RpgView *v);

void rpg_play_time(const RpgSide *s, char *buf, int n);

#endif
