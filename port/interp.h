/* interp.h — display-rate interpolation.  Presentation only.
 *
 * The simulation steps on the original clock: one logic frame is 4*FF33 ticks
 * of the 236.7 Hz timer (SPEED_FRAME_MS, 84.5 ms at the loader's speed 5,
 * about 11.8 fps).  Nothing here changes that clock, samples input, or writes
 * a Game.  A picture between two steps is a lerp of the previous step's
 * positions and the current step's:
 *
 *     shown = curr + (prev - curr) * (1 - alpha)
 *     alpha = time since the last logic step / step length, clamped to [0, 1]
 *
 * Alpha 0 is the previous position (the step has just landed; motion starts
 * now) and alpha 1 is the settled position.  The value is drawn and thrown
 * away.  Animation frames are not blended.  A teleport, a scene change, or any
 * jump larger than INTERP_SNAP_PX snaps to the current position.
 *
 * The indexed 8x8 blitter can only place a cell on a whole source pixel, so
 * interp_offsets splits each offset into that integer (what render.c already
 * understands) and a fractional remainder in about [-0.5, 0.5).  The fraction
 * is applied later, at output scale: HD art and an integer upscaler have more
 * than one output pixel per source pixel, and interp_output_shift turns the
 * fraction into whole output pixels.  At 1x the shift is 0, which is the snap
 * fallback — a fractional source pixel has no address in the 320x200 frame.
 */
#ifndef ZEL_INTERP_H
#define ZEL_INTERP_H
#include <stdint.h>
#include <stdio.h>
#include "render.h"

#define INTERP_SNAP_PX 24          /* a move bigger than this (3 cells) is a teleport */

enum { FR_ORIGINAL = 0, FR_VSYNC = 1, FR_HZ = 2 };

/* "original", "vsync", or a display rate in 15..360.  0 leaves *mode / *hz alone. */
int         frame_rate_parse(const char *s, int *mode, int *hz);
/* "original", "vsync", or the decimal rate.  The pointer is to a static buffer
 * for a numeric rate, so use it once per call. */
const char *frame_rate_spell(int mode, int hz);

/* alpha = elapsed/step, clamped to [0, 1].  A non-positive step is settled (1). */
double interp_alpha(double elapsed_ms, double step_ms);

/* 1 when this element must snap: an explicit flag, a scene/room change, or a
 * jump of more than limit_px on either axis. */
int interp_snap(int explicit_flag, int prev_scene, int curr_scene,
                double dx, double dy, double limit_px);

/* Snapping returns curr.  Otherwise curr + (prev - curr) * (1 - alpha), which
 * is the lerp from prev at alpha 0 to curr at alpha 1. */
double interp_lerp(double prev, double curr, double alpha, int snap);
/* The frame on screen.  Always the current frame: poses are not blended. */
int    interp_frame(int prev_frame, int curr_frame);

/* Whole source pixels the cell blitter can use, and the remainder.  Rounding
 * matches smooth_remaining (half away from zero) so the integer is the same
 * picture the smooth path would draw. */
void interp_split(double px, int *pixel, double *frac);

/* Output pixels to add to (source_x * scale) so a fractional source offset
 * lands on the output grid.  scale <= 1 is always 0: a 1x picture has no
 * output pixel to spare, and the cell blitter already rounded.  Otherwise
 * half-pixels round away from zero. */
int interp_output_shift(double frac, int scale);

/* Which element a blit belongs to.  IPEN_NONE is the HUD, a ghost, or anything
 * that must stay on the cell it was drawn on. */
enum {
    IPEN_NONE = -1,
    IPEN_WORLD = 0,
    IPEN_HERO,
    IPEN_OBJ,
    IPEN_SHOT,
    IPEN_MAG,
    IPEN_STRIP,                 /* town backdrop: 0 far, 1 y142, 2 y150 */
    IPEN_NPC,
    IPEN_FIX
};

/* Fractional remainders parallel to SmoothOfs, plus the screen-shake remainder.
 * The port has no camera-shake channel (nav's "shake" is an input macro).  The
 * field is here so a shake offset, if one is ever fed in, is interpolated the
 * same way and never written back. */
typedef struct InterpFrac {
    double wx, wy, hx, hy;
    double ox[MAX_OBJS], oy[MAX_OBJS];
    double sx[MAX_SHOTS + 1], sy[MAX_SHOTS + 1];
    double mx[4], my[4];
    double fx[3];
    double nx[SMOOTH_NPCS];
    double kx[SMOOTH_FIXES], ky[SMOOTH_FIXES];
    double shakex, shakey;
} InterpFrac;

/* Integer offsets for the cell blitter and the fractional remainder of each.
 * `shake_x/y` are the t=0 shake deltas in source pixels (prev - curr); they
 * are added to every playfield channel.  `snap` forces the settled picture
 * (all zeros): a teleport or a scene change. */
void interp_offsets(const SmoothOfs *start, double shake_x, double shake_y,
                    double alpha, int snap, SmoothOfs *out, InterpFrac *frac);

/* The fractions the next blits should read.  NULL means every pen is 0, which
 * is the engine's own path (make verify, headless, frame_rate=original). */
void interp_bind(const InterpFrac *frac);
void interp_pen(int slot, int index, double *fx, double *fy);

/* ---- fixed timestep -------------------------------------------------- */

typedef struct PaceClock {
    double horizon, logic_ms, present_ms, t, next_logic, next_present, last_logic;
    int    have_logic;          /* horizon and the step times are milliseconds */
} PaceClock;

void pace_clock_init(PaceClock *c, double seconds, double logic_ms, double present_ms);
/* 1 = a logic step is due (the caller steps the simulation and nothing else).
 * 0 = a present is due; *alpha is the interpolation weight and the simulation
 *     is not stepped.  -1 = the window is over.  Logic wins a tie, so a present
 *     never falls on the same instant as a step and cannot move one. */
int  pace_clock_next(PaceClock *c, double *alpha);

typedef struct PaceLogic {
    uint32_t tick;
    int      x, y;
    int      anim;              /* discrete pose, 0..3 */
    int      scene;
    uint32_t rng;
    uint32_t hash;              /* every logic tick folded in, presents do not */
} PaceLogic;

void pace_logic_init(PaceLogic *L);
void pace_logic_step(PaceLogic *L, uint8_t input);

typedef struct PaceResult {
    uint32_t hash;
    uint32_t logic_steps;
    uint32_t presents;
    int      alpha_ok;          /* every present alpha was inside [0, 1] */
    int      snap_ok;           /* discontinuities drew the current position */
    int      anim_ok;           /* no present showed a blended pose */
    double   logic_hz;
    double   present_hz;
} PaceResult;

/* `seconds` of one scripted replay.  present_ms <= 0 is frame_rate=original:
 * one settled present per logic step, alpha 1.  Otherwise presents land every
 * present_ms and, when interpolate is set, lerp.  The hash is logic ticks only. */
void pace_run(double seconds, double logic_ms, double present_ms, int interpolate,
              const uint8_t *script, int script_len, PaceResult *out);

/* Print original / 60 Hz / 144 Hz rows for the same replay and return 1 when
 * the three logic hashes and step counts match. */
int interp_selftest(FILE *out);

#endif
