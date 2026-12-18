/* dash.h — opt-in readouts on an expanded classic dashboard.
 *
 * hud_exp, the stamina bar, elemental status badges and the town / shrine
 * prompts used to float over the playfield.  They now sit in a band added
 * under the classic LIFE / PLACE / GOLD / ALMAS panel.
 *
 * The band exists only while one of those features is on AND the picture is
 * cavern or town play (scene 1 or 2, the same values App.scene uses).  Intro,
 * title, opening, demo, shops and the status screen pass scene 0: nothing is
 * drawn and the picture pointer and size come back unchanged.  With every
 * feature off, dash_compose returns the caller's buffer even during play, so
 * a headless run and the frame selftest stay byte-identical. */
#ifndef ZEL_DASH_H
#define ZEL_DASH_H
#include <stdint.h>

#define DASH_SCENE_OTHER 0
#define DASH_SCENE_CAVE  1
#define DASH_SCENE_TOWN  2

/* Source rows added under a 200-tall picture.  A uniformly scaled picture
 * adds this many rows times the scale. */
#define DASH_EXTRA 28

enum {
    DASH_LIFE = 0,
    DASH_PLACE,
    DASH_GOLD,
    DASH_ALMAS,
    DASH_SWORD,
    DASH_MAGIC,
    DASH_SHIELD,
    DASH_STAM,
    DASH_EXP,
    DASH_BADGE,
    DASH_PROMPT,
    DASH_NSLOT
};

typedef struct DashRect {
    int x, y, w, h;
} DashRect;

typedef struct DashFlags {
    int scene;       /* DASH_SCENE_*: 1 cavern/boss, 2 town, anything else is not play */
    int hud_exp;
    int stamina;
    int elemental;
    int bounty;      /* town_bounties feature */
    int puzzle;      /* cave_puzzles feature */
} DashFlags;

typedef struct DashPaint {
    int level;
    unsigned exp, need;
    int ready;                 /* a sage can raise this level */
    int stam_fill;             /* 0..100 */
    int stam_r, stam_g, stam_b;
    int pips;                  /* combo step 0..3 */
    int burn, freeze, shock, poison;
    const char *prompt;       /* "[B] Bounty Board", "[E] Examine", a toast, or NULL */
} DashPaint;

typedef struct DashLayout {
    int active;
    int extra;                 /* rows added under sh; 0 when inactive */
    int sw, sh;                /* the picture before the band */
    int out_w, out_h;
    int sx, sy;                /* pixel scale of that picture (1 on a 320x200 frame) */
    DashRect play;             /* the playfield; opt-in slots stay below it */
    DashRect zoom;             /* zoom=1 crop of the extended picture */
    DashRect full;             /* zoom=0: the whole extended picture */
    DashRect slot[DASH_NSLOT];
} DashLayout;

/* 1 when scene is cavern/boss or town play. */
int  dash_gameplay(int scene);

void dash_layout(int sw, int sh, const DashFlags *flags, DashLayout *out);

/* The stamina meter inside the STAM slot (label and combo pips sit beside it).
 * Returns 0 when that slot is hidden. */
int  dash_stam_bar(const DashLayout *L, DashRect *bar);

/* 1 when every visible slot sits inside both the zoom=0 picture and the
 * zoom=1 crop, and no two slots overlap.  Opt-in slots also miss the playfield. */
int  dash_layout_clear(const DashLayout *L);

/* Draw the band on a copy.  Returns `rgb` itself when the band is off.
 * *out_w / *out_h receive the picture size (taller only while active). */
const uint8_t *dash_compose(const uint8_t *rgb, int w, int h,
                            const DashFlags *flags, const DashPaint *paint,
                            int *out_w, int *out_h);

#endif
