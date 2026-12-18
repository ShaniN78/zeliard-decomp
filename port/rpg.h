/* rpg.h — phase 1 of the gradual RPG layer.
 *
 * The original grants levels only at a sage (kenjpro A28C / A2AC / A2B4).
 * This module reads that table and the player record.  It never writes the
 * record and never touches NAME.USR.  Kill counts and play time live in a
 * side file next to zeliard.ini.
 *
 * hud_exp and character_page default off.  The EXP readout is not drawn
 * here: the classic dashboard owns it, and only during play.  With the
 * character page closed, rpg_paint returns the caller's buffer unchanged.
 * rpg_note_kill is a no-op while unbound, so the selftest hash and the
 * original framebuffer stay as they were. */
#ifndef ZEL_RPG_H
#define ZEL_RPG_H
#include <stdint.h>
#include "skills.h"
#include "charms.h"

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
    unsigned file_build;                    /* 0 on a phase-1 file, 2 once attributes or charms are stored */
    SkillsState skills;
    CharmsState charms;
} RpgSide;

typedef struct RpgCanvas {
    uint8_t *px;
    int w, h, scale;
} RpgCanvas;

typedef struct RpgView {
    int hud;                                /* draw the EXP chip */
    int page;                               /* draw the character page */
    int scale;                              /* output pixels per source pixel */
    const struct Game *g;
    const RpgSide *side;
    int tab;                                /* 0 overview, then skills, then charms */
    int skills_on;
    int charms_on;
} RpgView;

void rpg_bind(RpgSide *s);                  /* NULL unbinds; kill notes no-op */
void rpg_note_kill(int cavern, int cls);    /* cavern 1..8, class 0..7 */
void rpg_tick(RpgSide *s, int speed);       /* one logic frame at FF33 speed */
/* Page time plus, when a build is active, retroactive point grants. */
void rpg_features_tick(RpgSide *s, const struct Game *g, int speed, int page_on);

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

/* Source-pixel drawing for the skills and charms pages. */
void rpg_canvas_fill(const RpgCanvas *c, int x, int y, int rw, int rh, int r, int g, int b, int a);
void rpg_canvas_stroke(const RpgCanvas *c, int x, int y, int rw, int rh, int t, int r, int g, int b);
int  rpg_canvas_text(const RpgCanvas *c, int sx, int sy, const char *s, int r, int g, int b);
int  rpg_canvas_text_fit(const RpgCanvas *c, int sx, int sy, int max_w, const char *s, int r, int g, int b);
int  rpg_canvas_text_width(const char *s);

/* Draw on a copy.  Returns `rgb` itself when there is nothing to add. */
const uint8_t *rpg_paint(const uint8_t *rgb, int w, int h, const RpgView *v);

void rpg_play_time(const RpgSide *s, char *buf, int n);

#endif
