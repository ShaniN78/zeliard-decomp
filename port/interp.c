/* interp.c — see interp.h.  Presentation only: no Game writes, no input. */
#include "interp.h"
#include "parallax.h"
#include "smooth.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

int frame_rate_parse(const char *s, int *mode, int *hz)
{
    if (!s || !s[0] || !mode || !hz) return 0;
    if (!strcmp(s, "original")) { *mode = FR_ORIGINAL; *hz = 0; return 1; }
    if (!strcmp(s, "vsync"))    { *mode = FR_VSYNC;    *hz = 0; return 1; }
    char *e = NULL;
    long n = strtol(s, &e, 10);
    if (e == s || !e || *e || n < 15 || n > 360) return 0;
    *mode = FR_HZ;
    *hz = (int)n;
    return 1;
}

const char *frame_rate_spell(int mode, int hz)
{
    static char buf[8];
    if (mode == FR_VSYNC) return "vsync";
    if (mode == FR_HZ) { snprintf(buf, sizeof buf, "%d", hz); return buf; }
    return "original";
}

double interp_alpha(double elapsed_ms, double step_ms)
{
    if (step_ms <= 0) return 1;
    double t = elapsed_ms / step_ms;
    if (t < 0) return 0;
    if (t > 1) return 1;
    return t;
}

int interp_snap(int explicit_flag, int prev_scene, int curr_scene,
                double dx, double dy, double limit_px)
{
    if (explicit_flag) return 1;
    if (prev_scene != curr_scene) return 1;
    if (limit_px < 0) limit_px = 0;
    if (fabs(dx) > limit_px || fabs(dy) > limit_px) return 1;
    return 0;
}

double interp_lerp(double prev, double curr, double alpha, int snap)
{
    if (snap) return curr;
    if (alpha <= 0) return prev;
    if (alpha >= 1) return curr;
    return curr + (prev - curr) * (1.0 - alpha);
}

int interp_frame(int prev_frame, int curr_frame)
{
    (void)prev_frame;
    return curr_frame;
}

void interp_split(double px, int *pixel, double *frac)
{
    int p = (int)(px < 0 ? px - 0.5 : px + 0.5);
    if (pixel) *pixel = p;
    if (frac) *frac = px - (double)p;
}

int interp_output_shift(double frac, int scale)
{
    if (scale <= 1) return 0;
    double v = frac * (double)scale;
    return (int)(v < 0 ? v - 0.5 : v + 0.5);
}

/* ---- offsets --------------------------------------------------------- */

static const InterpFrac *bound_frac;

void interp_bind(const InterpFrac *frac) { bound_frac = frac; }

static double chan_frac(int src, int rounded, double alpha, double shake)
{
    return (double)src * (1.0 - alpha) + shake - (double)rounded;
}

static void add_shake(int *pix, double *frac, double shake)
{
    if (!shake) return;
    double f = (double)*pix + *frac + shake;
    int p = 0;
    double r = 0;
    interp_split(f, &p, &r);
    *pix = p;
    *frac = r;
}

void interp_offsets(const SmoothOfs *start, double shake_x, double shake_y,
                    double alpha, int snap, SmoothOfs *out, InterpFrac *frac)
{
    if (out) memset(out, 0, sizeof *out);
    if (frac) memset(frac, 0, sizeof *frac);
    if (!start || !out || snap) return;
    if (alpha < 0) alpha = 0;
    if (alpha > 1) alpha = 1;
    smooth_ofs_at(start, alpha, out);
    if (!frac) return;
    double sx = shake_x * (1.0 - alpha), sy = shake_y * (1.0 - alpha);
    frac->wx = chan_frac(start->wx, out->wx, alpha, 0);
    frac->wy = chan_frac(start->wy, out->wy, alpha, 0);
    frac->hx = chan_frac(start->hx, out->hx, alpha, 0);
    frac->hy = chan_frac(start->hy, out->hy, alpha, 0);
    add_shake(&out->wx, &frac->wx, sx);
    add_shake(&out->wy, &frac->wy, sy);
    add_shake(&out->hx, &frac->hx, sx);
    add_shake(&out->hy, &frac->hy, sy);
    for (int i = 0; i < MAX_OBJS; i++) {
        frac->ox[i] = chan_frac(start->ox[i], out->ox[i], alpha, 0);
        frac->oy[i] = chan_frac(start->oy[i], out->oy[i], alpha, 0);
        add_shake(&out->ox[i], &frac->ox[i], sx);
        add_shake(&out->oy[i], &frac->oy[i], sy);
    }
    for (int i = 0; i <= MAX_SHOTS; i++) {
        frac->sx[i] = chan_frac(start->sx[i], out->sx[i], alpha, 0);
        frac->sy[i] = chan_frac(start->sy[i], out->sy[i], alpha, 0);
        add_shake(&out->sx[i], &frac->sx[i], sx);
        add_shake(&out->sy[i], &frac->sy[i], sy);
    }
    for (int i = 0; i < 4; i++) {
        frac->mx[i] = chan_frac(start->mx[i], out->mx[i], alpha, 0);
        frac->my[i] = chan_frac(start->my[i], out->my[i], alpha, 0);
        add_shake(&out->mx[i], &frac->mx[i], sx);
        add_shake(&out->my[i], &frac->my[i], sy);
    }
    for (int i = 0; i < SMOOTH_FIXES; i++) {
        frac->kx[i] = chan_frac(start->kx[i], out->kx[i], alpha, 0);
        frac->ky[i] = chan_frac(start->ky[i], out->ky[i], alpha, 0);
        add_shake(&out->kx[i], &frac->kx[i], sx);
        add_shake(&out->ky[i], &frac->ky[i], sy);
    }
    for (int i = 0; i < 3; i++) {
        frac->fx[i] = chan_frac(start->fx[i], out->fx[i], alpha, 0);
        add_shake(&out->fx[i], &frac->fx[i], sx);
    }
    for (int i = 0; i < SMOOTH_NPCS; i++) {
        frac->nx[i] = chan_frac(start->nx[i], out->nx[i], alpha, 0);
        add_shake(&out->nx[i], &frac->nx[i], sx);
    }
    /* the shake's own remainder, after it has been folded into the channels */
    int sp = 0;
    interp_split(sx, &sp, &frac->shakex);
    interp_split(sy, &sp, &frac->shakey);
    if (sx || sy) {
        SmoothOfs z;
        memset(&z, 0, sizeof z);
        out->active = !smooth_same(out, &z);
    }
}

void interp_pen(int slot, int index, double *fx, double *fy)
{
    double x = 0, y = 0;
    const InterpFrac *f = bound_frac;
    if (f && slot != IPEN_NONE) {
        switch (slot) {
        case IPEN_WORLD: x = f->wx; y = f->wy; break;
        case IPEN_HERO:  x = f->hx; y = f->hy; break;
        case IPEN_OBJ:
            if (index >= 0 && index < MAX_OBJS) { x = f->ox[index]; y = f->oy[index]; }
            break;
        case IPEN_SHOT:
            if (index >= 0 && index <= MAX_SHOTS) { x = f->sx[index]; y = f->sy[index]; }
            break;
        case IPEN_MAG:
            if (index >= 0 && index < 4) { x = f->mx[index]; y = f->my[index]; }
            break;
        case IPEN_STRIP:
            if (index >= 0 && index < 3) x = f->fx[index];
            break;
        case IPEN_NPC:
            if (index >= 0 && index < SMOOTH_NPCS) x = f->nx[index];
            break;
        case IPEN_FIX:
            if (index >= 0 && index < SMOOTH_FIXES) { x = f->kx[index]; y = f->ky[index]; }
            break;
        default: break;
        }
    }
    if (fx) *fx = x;
    if (fy) *fy = y;
}

/* ---- clock ----------------------------------------------------------- */

void pace_clock_init(PaceClock *c, double seconds, double logic_ms, double present_ms)
{
    memset(c, 0, sizeof *c);
    c->horizon = seconds * 1000.0;          /* the window is in seconds; steps are in ms */
    c->logic_ms = logic_ms > 0 ? logic_ms : 84.5;
    c->present_ms = present_ms;
    c->next_logic = 0;
    c->next_present = 0;
    c->last_logic = 0;
}

int pace_clock_next(PaceClock *c, double *alpha)
{
    if (!c) return -1;
    int logic_due = c->next_logic <= c->horizon + 1e-4;
    int pres_due = c->present_ms > 0 && c->next_present <= c->horizon + 1e-4;
    if (!logic_due && !pres_due) return -1;
    int do_logic = !pres_due || (logic_due && c->next_logic <= c->next_present + 1e-9);
    if (do_logic) {
        c->t = c->next_logic;
        c->last_logic = c->t;
        c->have_logic = 1;
        c->next_logic += c->logic_ms;
        /* the step's own picture is not also a blended present at the same instant */
        if (c->present_ms > 0 && c->next_present <= c->t + 1e-4)
            c->next_present = c->t + c->present_ms;
        if (alpha) *alpha = 1;          /* a logic step is not a blended present */
        return 1;
    }
    c->t = c->next_present;
    c->next_present += c->present_ms;
    double elapsed = c->have_logic ? c->t - c->last_logic : 0;
    if (alpha) *alpha = interp_alpha(elapsed, c->logic_ms);
    return 0;
}

static uint32_t fold(uint32_t h, uint32_t v)
{
    h ^= v;
    return h * 16777619u;
}

void pace_logic_init(PaceLogic *L)
{
    memset(L, 0, sizeof *L);
    L->rng = 1;
    L->scene = 1;
    L->hash = 2166136261u;
}

void pace_logic_step(PaceLogic *L, uint8_t input)
{
    L->tick++;
    L->rng = L->rng * 1664525u + 1013904223u;
    L->anim = (int)(L->tick & 3);               /* a pose index, never a blend */
    if ((L->tick % 40) == 0) {
        L->x += 400;                            /* a teleport */
        L->scene ^= 1;                          /* and a room change */
    } else {
        if (input & 1) L->x += 8;
        if (input & 2) L->y += 8;
        if (input & 4) L->y -= 8;
        if (input & 8) L->x -= 8;
    }
    L->hash = fold(L->hash, L->tick);
    L->hash = fold(L->hash, (uint32_t)L->x);
    L->hash = fold(L->hash, (uint32_t)L->y);
    L->hash = fold(L->hash, (uint32_t)L->anim);
    L->hash = fold(L->hash, (uint32_t)L->scene);
    L->hash = fold(L->hash, L->rng);
    L->hash = fold(L->hash, input);
}

static int between(double v, double a, double b)
{
    double lo = a < b ? a : b, hi = a > b ? a : b;
    return v >= lo - 1e-6 && v <= hi + 1e-6;
}

void pace_run(double seconds, double logic_ms, double present_ms, int interpolate,
              const uint8_t *script, int script_len, PaceResult *out)
{
    memset(out, 0, sizeof *out);
    out->alpha_ok = 1;
    out->snap_ok = 1;
    out->anim_ok = 1;
    if (!script || script_len < 1) script_len = 1;
    PaceClock clk;
    pace_clock_init(&clk, seconds, logic_ms, present_ms);
    PaceLogic cur, prev;
    pace_logic_init(&cur);
    prev = cur;
    int steps = 0;
    double alpha = 0;
    for (;;) {
        int ev = pace_clock_next(&clk, &alpha);
        if (ev < 0) break;
        if (ev == 1) {
            prev = cur;
            uint8_t in = script ? script[steps % script_len] : 0;
            pace_logic_step(&cur, in);
            steps++;
            out->hash = cur.hash;
            if (present_ms <= 0) {
                /* original: one settled present, alpha 1, the current pose */
                out->presents++;
                if (interp_frame(prev.anim, cur.anim) != cur.anim) out->anim_ok = 0;
            }
            continue;
        }
        if (alpha < 0 || alpha > 1) out->alpha_ok = 0;
        out->presents++;
        int disc = interp_snap(0, prev.scene, cur.scene,
                               (double)cur.x - prev.x, (double)cur.y - prev.y, INTERP_SNAP_PX);
        double use = interpolate ? alpha : 1.0;
        double vx = interp_lerp(prev.x, cur.x, use, disc);
        double vy = interp_lerp(prev.y, cur.y, use, disc);
        int shown = interp_frame(prev.anim, cur.anim);
        if (shown != cur.anim) out->anim_ok = 0;
        if (disc) {
            if (vx != cur.x || vy != cur.y) out->snap_ok = 0;
        } else if (interpolate) {
            if (!between(vx, prev.x, cur.x) || !between(vy, prev.y, cur.y)) out->snap_ok = 0;
        }
        (void)vx; (void)vy;                 /* visual only: cur is unchanged */
    }
    out->logic_steps = (uint32_t)steps;
    double span = seconds > 0 ? seconds : 1;
    /* intervals across the window, so 60 steps in 5 s of an 84.5 ms clock is 11.8 Hz */
    out->logic_hz = steps > 1 ? (steps - 1) / span : steps / span;
    out->present_hz = out->presents / span;
}

int interp_selftest(FILE *out)
{
    static const uint8_t script[] = { 1, 1, 1, 0, 2, 0, 8, 1 };
    PaceResult orig, vs, hz;
    pace_run(5.0, 84.5, 0, 0, script, (int)sizeof script, &orig);
    pace_run(5.0, 84.5, 1000.0 / 60.0, 1, script, (int)sizeof script, &vs);
    pace_run(5.0, 84.5, 1000.0 / 144.0, 1, script, (int)sizeof script, &hz);
    if (!out) out = stderr;
    fprintf(out, "FR original  logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            orig.logic_hz, orig.present_hz, orig.logic_steps, orig.presents, orig.hash);
    fprintf(out, "FR vsync     logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            vs.logic_hz, vs.present_hz, vs.logic_steps, vs.presents, vs.hash);
    fprintf(out, "FR 144       logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            hz.logic_hz, hz.present_hz, hz.logic_steps, hz.presents, hz.hash);
    /* Parallax is armed only while a picture is drawn.  Turning it on must not
     * change the logic hash of this replay. */
    int px_was = parallax_enabled();
    parallax_set_enabled(1);
    PaceResult px;
    pace_run(5.0, 84.5, 1000.0 / 60.0, 1, script, (int)sizeof script, &px);
    parallax_set_enabled(px_was);
    fprintf(out, "FR parallax-on logic_fps=%.3f present_fps=%.3f steps=%u presents=%u hash=%08x\n",
            px.logic_hz, px.present_hz, px.logic_steps, px.presents, px.hash);
    int ok = orig.hash == vs.hash && vs.hash == hz.hash && hz.hash == px.hash
          && orig.logic_steps == vs.logic_steps && vs.logic_steps == hz.logic_steps
          && px.logic_steps == orig.logic_steps && px.presents == vs.presents
          && orig.alpha_ok && vs.alpha_ok && hz.alpha_ok
          && orig.snap_ok && vs.snap_ok && hz.snap_ok
          && hz.presents > vs.presents && vs.presents > orig.presents;
    fprintf(out, "FR logic %s (hash %08x, %u steps)\n", ok ? "identical" : "MISMATCH", orig.hash, orig.logic_steps);
    return ok;
}
