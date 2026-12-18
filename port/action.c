/* action.c — opt-in action combat and movement.  See action.h and
 * docs/ACTION_COMBAT.md.  While every switch is off this file never writes
 * the Game. */
#include "action.h"
#include "physics.h"
#include "config.h"
#include "present.h"
#include "audio.h"
#include <stdlib.h>
#include <string.h>

static int stamina_on, roll_on, parry_on, styles_on, crouch_on;

static int stamina;
static int regen_delay;
static int spent;

static int roll_left;          /* logic ticks still in the roll */
static int roll_moves;         /* cells still to travel */
static int roll_dir;           /* -1 left, +1 right */
static int roll_low;           /* started from a crouch: keep the short hitbox */
static int roll_cool;
static int iframes;

static int parry_window;
static int parry_recover;
static int parry_latch;        /* a success already landed this step */
static int parry_flash;
static int parry_just;         /* opened this step: don't tick the window yet */

static int charge_hold;
static int combo;              /* 0 idle, 1..3 the hit that is out or just ended */
static int combo_window;
static int kind;               /* ACTION_KIND_* of the swing in progress */
static int prev_attacking;
static int crawl_flip;

static int tap_dir;            /* -1, 0, +1 */
static int tap_age;
static int prev_dir;

static int roll_edge, parry_edge;

static uint8_t bonus_mul[MAX_OBJS];
static uint8_t bonus_add[MAX_OBJS];

static int live(void)
{
    return stamina_on || roll_on || parry_on || styles_on || crouch_on;
}

static int flag_of(int master, int specific)
{
    if (specific >= 0) return specific != 0;
    return master > 0;
}

void action_reset(void)
{
    stamina_on = roll_on = parry_on = styles_on = crouch_on = 0;
    stamina = 0;
    regen_delay = spent = 0;
    roll_left = roll_moves = roll_dir = roll_low = roll_cool = iframes = 0;
    parry_window = parry_recover = parry_latch = parry_flash = parry_just = 0;
    charge_hold = combo = combo_window = kind = prev_attacking = crawl_flip = 0;
    tap_dir = tap_age = prev_dir = 0;
    roll_edge = parry_edge = 0;
    memset(bonus_mul, 0, sizeof bonus_mul);
    memset(bonus_add, 0, sizeof bonus_add);
}

void action_apply_config(const struct Config *cfg, int headless)
{
    action_reset();
    if (!cfg || headless) return;
    int master = cfg->action_combat > 0;
    stamina_on = flag_of(master, cfg->action_stamina);
    roll_on    = flag_of(master, cfg->action_dodge);
    parry_on   = flag_of(master, cfg->action_parry);
    styles_on  = flag_of(master, cfg->action_styles);
    crouch_on  = flag_of(master, cfg->action_crouch);
    if (stamina_on) stamina = ACTION_STAMINA_MAX;
}

int action_enabled(void) { return live(); }

void action_set_buttons(int roll_held, int edge, int p_edge)
{
    (void)roll_held;
    if (!live()) return;
    if (edge) roll_edge = 1;
    if (p_edge) parry_edge = 1;
    if (!roll_held && !edge && !p_edge) roll_edge = parry_edge = 0;
}

int action_stamina(void) { return stamina_on ? stamina : 0; }
int action_roll_active(void) { return roll_left > 0; }
int action_parry_open(void) { return parry_window > 0; }
int action_combo(void) { return styles_on ? combo : 0; }
int action_attack_kind(void) { return styles_on ? kind : 0; }

int action_phasing(const struct Game *g)
{
    (void)g;
    return roll_on && roll_left > 0;
}

int action_iframes(const struct Game *g)
{
    (void)g;
    return iframes > 0;
}

static int pay(int cost)
{
    if (!stamina_on) return 1;
    if (stamina < cost) return 0;
    stamina -= cost;
    spent = 1;
    return 1;
}

static void refund_mp(Game *g)
{
    if (!g) return;
    int sel = g->magic_sel;
    if (sel >= 1 && sel <= 7) {
        int i = sel - 1;
        if (g->magic_count[i] < g->magic_max[i]) g->magic_count[i]++;
    }
}

static void shove(Game *g, MapObj *o, int tiles)
{
    if (!g || !o || !g->map || tiles <= 0) return;
    if (o->type & 0x40) return;                          /* harmless / item */
    int width = g->map->width > 0 ? g->map->width : 1;
    int hero = game_hero_map_col(g) + 1;
    int col = (int)o->col;
    int dir = col < hero ? -1 : 1;
    col += dir * tiles;
    while (col < 0) col += width;
    while (col >= width) col -= width;
    o->col = (uint16_t)col;
    o->hit = (uint8_t)((o->hit & 0x80) | 0x60 | 1);      /* pending sword hit, stunned */
}

static void stagger_nearby(Game *g)
{
    if (!g) return;
    int hero = game_hero_map_col(g);
    int row = game_hero_map_row(g);
    for (int i = 0; i < g->nobj; i++) {
        MapObj *o = &g->obj[i];
        if ((o->col >> 8) == 0xFF) continue;
        if (o->type & 0x40) continue;
        int dc = (int)o->col - hero;
        if (dc < 0) dc = -dc;
        int dr = (int)o->row - row;
        if (dr < 0) dr = -dr;
        if (dc <= 3 && dr <= 3) shove(g, o, 2);
    }
}

static void parry_succeed(Game *g)
{
    parry_window = 0;
    parry_just = 0;
    parry_recover = ACTION_PARRY_RECOVER;
    parry_latch = 1;
    parry_flash = 8;
    if (stamina_on) {
        stamina += ACTION_PARRY_REFUND;
        if (stamina > ACTION_STAMINA_MAX) stamina = ACTION_STAMINA_MAX;
        regen_delay = ACTION_REGEN_DELAY / 2;
    }
    refund_mp(g);
    stagger_nearby(g);
    if (g) {
        SFX_SET(g->sfx_request, 0x0A);
        g->hero_hit_flash = 0xFF;
    }
}

int action_parry_contact(struct Game *g)
{
    if (!parry_on) return 0;
    if (parry_latch) return 1;
    if (!parry_window) return 0;
    parry_succeed(g);
    return 1;
}

static void reflect_shot(Shot *s)
{
    int d = s->flags & 7;
    /* Horizontal and diagonal shots bounce back.  Straight up / down are
     * cancelled: there is no sensible facing to send them. */
    static const int rev[8] = { 4, 3, -1, 1, 0, 7, -1, 5 };
    int nd = rev[d];
    if (nd < 0) { s->col = 0; return; }
    s->flags = (uint8_t)((s->flags & ~7) | nd);
    switch (nd) {
    case 0: s->col++; break;
    case 1: s->col++; s->row = (uint8_t)((s->row - 1) & 63); break;
    case 3: if (s->col) s->col--; s->row = (uint8_t)((s->row - 1) & 63); break;
    case 4: if (s->col) s->col--; break;
    case 5: if (s->col) s->col--; s->row = (uint8_t)((s->row + 1) & 63); break;
    case 7: s->col++; s->row = (uint8_t)((s->row + 1) & 63); break;
    default: s->col = 0; return;
    }
    if (!s->col) s->col = 1;                             /* 0 means the shot is dead */
}

int action_parry_shot(struct Game *g, Shot *s)
{
    if (!parry_on || !s) return 0;
    if (!parry_latch && !parry_window) return 0;
    if (!parry_latch) parry_succeed(g);
    reflect_shot(s);
    return 1;
}

static int guarding(const Game *g)
{
    return crouch_on && g && g->crouching && (g->dirs & DIR_DOWN) &&
           g->vstate == V_GROUND && !g->on_ladder && !roll_left;
}

unsigned action_guard_damage(struct Game *g, unsigned dmg)
{
    if (!guarding(g) || !dmg) return dmg;
    if (stamina_on && stamina < ACTION_GUARD_COST) return dmg;
    if (stamina_on) pay(ACTION_GUARD_COST);
    /* A braced shield takes half.  Bare arms take a quarter.  A hit of 1
     * against a shield is chipped to 0; without a shield it still lands. */
    unsigned cut = g->shield ? dmg / 2 : dmg / 4;
    if (g->shield && dmg > 0 && cut == 0) cut = 1;
    return dmg > cut ? dmg - cut : 0;
}

uint8_t action_adjust_damage(const struct Game *g, const MapObj *o, uint8_t dmg)
{
    if (!styles_on || !g || !o) return dmg;
    int i = (int)(o - g->obj);
    if (i < 0 || i >= MAX_OBJS) return dmg;
    unsigned mul = bonus_mul[i];
    unsigned add = bonus_add[i];
    bonus_mul[i] = 0;
    bonus_add[i] = 0;
    if (mul < 2 && !add) return dmg;
    unsigned v = dmg;
    if (mul >= 2) v *= mul;
    v += add;
    return (uint8_t)(v > 255 ? 255 : v);
}

static void note_bonus(const Game *g, MapObj *o, int mul, int add)
{
    if (!g || !o) return;
    int i = (int)(o - g->obj);
    if (i < 0 || i >= g->nobj || i >= MAX_OBJS) return;
    if (mul > bonus_mul[i]) bonus_mul[i] = (uint8_t)mul;
    if (add > bonus_add[i]) bonus_add[i] = (uint8_t)add;
}

static int cell_at(const Game *g, int dr, int dc)
{
    int base = game_hero_cell(g);
    if (g->crouching) base = game_ring_add(g, base, ring_w(g));
    return game_ring_add(g, base, ring_delta(g, dr, dc));
}

static MapObj *sprite_at(Game *g, int dr, int dc)
{
    uint8_t v = g->ring[cell_at(g, dr, dc)];
    if (!(v & 0x80)) return NULL;
    int i = v & 0x7F;
    if (i >= g->nobj) return NULL;
    return &g->obj[i];
}

static void stamp_hit(Game *g, MapObj *o)
{
    if (!o || (o->type & 0x20) || (o->hit & 0x20)) return;
    o->hit = (uint8_t)((o->hit & 0xE0) | 0x40 | 1);
    (void)g;
}

static int ahead_unsafe(const Game *g, int left)
{
    int base = game_hero_cell(g);
    int dc = left ? 0 : 2;
    int r0 = g->crouching ? 1 : 0;
    int rows = g->crouching ? 2 : 3;
    for (int r = 0; r < rows; r++) {
        uint8_t v = g->ring[game_ring_add(g, base, ring_delta(g, r0 + r, dc))];
        if (v & 0x80) continue;
        if (game_cell_hazard(g, v)) return 1;
    }
    uint8_t fl = g->ring[game_ring_add(g, base, ring_delta(g, 3, dc))];
    if (fl & 0x80) return 0;
    if (game_passable_body(g, fl)) return 1;             /* open floor: a ledge */
    return 0;
}

static void begin_roll(Game *g)
{
    if (!roll_on || !g || roll_left || roll_cool) return;
    if (g->hero_dead || g->on_ladder || g->vstate != V_GROUND) return;
    if (g->walk_in || g->encounter_frames) return;
    if (!pay(ACTION_ROLL_COST)) return;
    int dir = (g->hero_flags & FACE_LEFT) ? -1 : 1;
    if (g->dirs & DIR_LEFT) dir = -1;
    if (g->dirs & DIR_RIGHT) dir = 1;
    roll_dir = dir;
    roll_left = ACTION_ROLL_TICKS;
    roll_moves = ACTION_ROLL_TILES;
    iframes = ACTION_ROLL_TICKS;
    roll_low = (g->crouching || (g->dirs & DIR_DOWN)) ? 1 : 0;
    if (roll_low) { g->crouching = 0xFF; g->crouch_release = 0; }
    g->attacking = 0;
    g->attack_var = 0;
    kind = ACTION_KIND_NONE;
    charge_hold = 0;
    SFX_SET(g->sfx_request, 4);
}

static void note_double_tap(const Game *g)
{
    if (!roll_on || !g) return;
    int dir = 0;
    if (g->dirs & DIR_LEFT) dir = -1;
    else if (g->dirs & DIR_RIGHT) dir = 1;
    if (tap_age > 0) tap_age--;
    if (dir && dir != prev_dir) {
        if (tap_dir == dir && tap_age > 0) roll_edge = 1;
        tap_dir = dir;
        tap_age = ACTION_TAP_WINDOW;
    }
    prev_dir = dir;
}

static void tick_stamina(void)
{
    if (!stamina_on) return;
    int busy = roll_left > 0 || parry_window > 0 || charge_hold > 0;
    if (spent) { regen_delay = ACTION_REGEN_DELAY; spent = 0; }
    else if (regen_delay > 0) regen_delay--;
    else if (!busy && stamina < ACTION_STAMINA_MAX) {
        stamina += ACTION_REGEN_STEP;
        if (stamina > ACTION_STAMINA_MAX) stamina = ACTION_STAMINA_MAX;
    }
}

void action_begin_step(struct Game *g)
{
    if (!live() || !g) return;
    parry_latch = 0;
    if (parry_flash > 0) parry_flash--;
    if (roll_cool > 0) roll_cool--;
    if (parry_recover > 0 && !parry_window) parry_recover--;
    if (parry_window && !parry_just) {
        parry_window--;
        if (!parry_window) parry_recover = ACTION_PARRY_RECOVER;
    }
    parry_just = 0;
    if (iframes > roll_left) iframes = roll_left;
    if (!roll_left) iframes = 0;

    if (styles_on) {
        int atk = g->attacking != 0;
        if (prev_attacking && !atk) {
            if (kind == ACTION_KIND_COMBO && combo > 0)
                combo_window = ACTION_COMBO_WINDOW;
            else if (kind != ACTION_KIND_COMBO)
                combo = 0;
            kind = ACTION_KIND_NONE;
        }
        if (!atk && combo_window > 0 && --combo_window == 0) combo = 0;
        prev_attacking = atk;
    }

    tick_stamina();
    if (g->hero_dead || g->walk_in || g->encounter_frames || g->on_ladder) {
        roll_edge = parry_edge = 0;
        return;
    }
    note_double_tap(g);
    if (parry_edge && parry_on && !parry_window && !parry_recover && g->vstate == V_GROUND) {
        if (pay(ACTION_PARRY_COST)) {
            parry_window = ACTION_PARRY_WINDOW;
            parry_just = 1;
            SFX_SET(g->sfx_request, 8);
        }
    }
    if (roll_edge) begin_roll(g);
    roll_edge = parry_edge = 0;
}

int action_roll_control(struct Game *g)
{
    if (!roll_left || !g) return 0;
    if (roll_low) { g->crouching = 0xFF; g->crouch_release = 0; }
    if (roll_dir < 0) g->hero_flags = (uint8_t)((g->hero_flags & ~WALKING) | FACE_LEFT);
    else g->hero_flags = (uint8_t)(g->hero_flags & ~(WALKING | FACE_LEFT));
    g->hero_anim = 0;
    if (g->vstate != V_GROUND || g->on_ladder) {
        roll_left = roll_moves = iframes = 0;
        roll_cool = ACTION_ROLL_COOLDOWN;
        return 1;
    }
    if (roll_moves > 0) {
        int left = roll_dir < 0;
        if (ahead_unsafe(g, left) || game_push_hero(g, left)) {
            roll_left = roll_moves = 0;
            iframes = 0;
            roll_cool = ACTION_ROLL_COOLDOWN;
            return 1;
        }
        roll_moves--;
        g->hero_flags |= WALKING;
    }
    roll_left--;
    iframes = roll_left;
    if (!roll_left) roll_cool = ACTION_ROLL_COOLDOWN;
    return 1;
}

void action_hold_crouch(struct Game *g)
{
    if (!crouch_on || !g) return;
    if (roll_left) return;
    if (!(g->dirs & DIR_DOWN) || g->vstate != V_GROUND || g->on_ladder) return;
    g->crouching = 0xFF;
    g->crouch_release = 0;
}

void action_crawl(struct Game *g, int left)
{
    if (!crouch_on || !g || !g->crouching || roll_left) return;
    /* Half walking speed: one cell every other logic tick.  The crouch is
     * already set, so try_move skips the head row and a 2-tile passage fits. */
    crawl_flip ^= 1;
    if (!crawl_flip) return;
    if (game_push_hero(g, left)) return;
    g->hero_flags |= WALKING;
    g->hero_anim = (uint8_t)((g->hero_anim + 1) & 0x7F);
    g->walk_dir = left ? 2 : 1;
}

static void start_swing(Game *g, int attack_type, int k)
{
    g->attack_type = (uint8_t)attack_type;
    g->attack_var = 0;
    g->attacking = 0xFF;
    g->btn1_edge = g->btn2_edge = 0;
    g->thrust_latch = 0;
    kind = k;
    charge_hold = 0;
    SFX_SET(g->sfx_request, attack_type == 0 ? 3 : 4);
}

static void start_combo(Game *g)
{
    if (combo_window > 0 && combo >= 1 && combo < 3) combo++;
    else combo = 1;
    combo_window = 0;
    start_swing(g, 0, ACTION_KIND_COMBO);
}

static void release_attack(Game *g, int held)
{
    if (g->attacking || g->casting) return;
    if (g->vstate != V_GROUND) {
        if (g->dirs & DIR_DOWN) start_swing(g, 2, ACTION_KIND_PLUNGE);
        else start_swing(g, 0, ACTION_KIND_COMBO);
        return;
    }
    if ((g->dirs & DIR_UP) && held < ACTION_CHARGE_HOLD) {
        start_swing(g, 1, ACTION_KIND_UP);
        return;
    }
    if (held >= ACTION_CHARGE_HOLD && pay(ACTION_CHARGE_COST))
        start_swing(g, 0, ACTION_KIND_CHARGE);
    else
        start_combo(g);
}

int action_sword_input(struct Game *g)
{
    if (!g) return 0;
    if (roll_left) { g->btn1_edge = 0; return 1; }
    if (!styles_on) return 0;
    if (!g->sword) return 0;

    int airborne = g->vstate != V_GROUND && !g->conveyor;
    if ((g->buttons & 1) && airborne && (g->dirs & DIR_DOWN) && !g->attacking && !g->casting) {
        start_swing(g, 2, ACTION_KIND_PLUNGE);
        return 1;
    }
    if (g->btn1_edge && !g->attacking && !g->casting && g->vstate == V_GROUND && (g->dirs & DIR_UP)) {
        start_swing(g, 1, ACTION_KIND_UP);
        return 1;
    }
    if (g->buttons & 1) {
        if (!g->attacking && !g->casting && g->vstate == V_GROUND && !(g->dirs & DIR_UP))
            charge_hold++;
        g->btn1_edge = 0;
        return 1;
    }
    if (charge_hold > 0) {
        int held = charge_hold;
        charge_hold = 0;
        g->btn1_edge = 0;
        release_attack(g, held);
        return 1;
    }
    g->btn1_edge = 0;
    return 1;
}

static void mark_fresh(Game *g, int mul, int add, int knock)
{
    for (int i = 0; i < g->nobj; i++) {
        MapObj *o = &g->obj[i];
        if ((o->hit & 0x1F) != 1 || !(o->hit & 0x40)) continue;
        note_bonus(g, o, mul, add);
        if (knock) shove(g, o, knock);
    }
}

static void wave_ahead(Game *g)
{
    /* Two cells past the sprite, at chest and waist height.  Facing right the
     * sprite occupies columns 0..2, so the wave is columns 3 and 4.  Facing
     * left it is columns -1 and -2. */
    int left = (g->hero_flags & FACE_LEFT) != 0;
    static const int drs[] = { 1, 1, 2 };
    static const int dcs[] = { 3, 4, 3 };
    for (int n = 0; n < 3; n++) {
        int dc = left ? -(dcs[n] - 2) : dcs[n];
        MapObj *o = sprite_at(g, drs[n], dc);
        if (!o) continue;
        stamp_hit(g, o);
    }
}

static void bounce(Game *g)
{
    for (int n = 0; n < 2; n++) {
        int head = game_ring_add(g, game_hero_cell(g), ring_delta(g, -1, 1));
        if (!game_passable_wall(g, g->ring[head])) break;
        if (g->hero_scr_row > 1) g->hero_scr_row--;
        else g->scroll_row = (uint8_t)(g->scroll_row - 1);
    }
    g->vstate = V_FALL;
    g->rise_rows = 0;
    g->fall_rows = 0;
    g->hero_anim = 0;
    SFX_SET(g->sfx_request, 4);
}

void action_after_blade(struct Game *g)
{
    if (!styles_on || !g || !g->attacking) return;
    if (kind == ACTION_KIND_CHARGE) {
        wave_ahead(g);
        mark_fresh(g, 2, 0, 2);
        return;
    }
    if (kind == ACTION_KIND_COMBO && combo >= 3) {
        mark_fresh(g, 1, 2, 1);
        return;
    }
    if (kind == ACTION_KIND_PLUNGE) {
        int hit = 0;
        for (int i = 0; i < g->nobj; i++) {
            MapObj *o = &g->obj[i];
            if ((o->hit & 0x1F) == 1 && (o->hit & 0x40)) hit = 1;
        }
        /* The down-thrust shape already covers the cells under his feet.
         * A sprite sitting there that the shape missed still counts. */
        if (!hit) {
            MapObj *o = sprite_at(g, 3, 1);
            if (o && !(o->type & 0x20)) { stamp_hit(g, o); hit = 1; }
        }
        if (hit) bounce(g);
    }
}

/* -------------------------------------------------------------- the bar */

int action_hud_query(ActionHud *out, int sw, int sh)
{
    if (!stamina_on || !out || sw < 8 || sh < 8) return 0;
    int scale = 1;
    if (sw >= 2 * PRESENT_ZOOM_REF_W && (sw % PRESENT_ZOOM_REF_W) == 0 &&
        sh >= PRESENT_ZOOM_REF_H && (sh % PRESENT_ZOOM_REF_H) == 0)
        scale = sw / PRESENT_ZOOM_REF_W;
    memset(out, 0, sizeof *out);
    out->x = (PRESENT_ZOOM_X + 4) * scale;
    out->y = (PRESENT_ZOOM_Y + 2) * scale;
    out->w = 40 * scale;
    out->h = 4 * scale;
    if (out->x + out->w > sw) out->x = sw - out->w;
    if (out->y + out->h > sh) out->y = sh - out->h;
    if (out->x < 0) out->x = 0;
    if (out->y < 0) out->y = 0;
    out->fill = stamina * 100 / ACTION_STAMINA_MAX;
    if (out->fill < 0) out->fill = 0;
    if (out->fill > 100) out->fill = 100;
    out->pips = combo;
    out->flash = parry_flash > 0 || charge_hold >= ACTION_CHARGE_HOLD;
    out->br = 16; out->bg = 20; out->bb = 32;
    if (parry_flash > 0) { out->fr = 140; out->fg = 230; out->fb = 255; }
    else if (charge_hold >= ACTION_CHARGE_HOLD) { out->fr = 245; out->fg = 245; out->fb = 255; }
    else if (stamina < 30) { out->fr = 230; out->fg = 150; out->fb = 50; }
    else { out->fr = 70; out->fg = 200; out->fb = 120; }
    return 1;
}

static void paint_px(uint8_t *px, int w, int h, int x, int y, int r, int g, int b)
{
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    uint8_t *p = px + ((size_t)y * (size_t)w + (size_t)x) * 3;
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
}

const uint8_t *action_paint(const uint8_t *rgb, int w, int h, int scale)
{
    ActionHud hud;
    if (!rgb || w <= 0 || h <= 0 || !action_hud_query(&hud, w, h)) return rgb;
    (void)scale;
    size_t n = (size_t)w * (size_t)h * 3;
    static uint8_t *buf;
    static size_t cap;
    if (n > cap) {
        uint8_t *p = (uint8_t *)realloc(buf, n);
        if (!p) return rgb;
        buf = p;
        cap = n;
    }
    memcpy(buf, rgb, n);
    for (int y = hud.y; y < hud.y + hud.h; y++)
        for (int x = hud.x; x < hud.x + hud.w; x++) {
            int rel = x - hud.x;
            int filled = rel * 100 < hud.w * hud.fill;
            if (filled) paint_px(buf, w, h, x, y, hud.fr, hud.fg, hud.fb);
            else paint_px(buf, w, h, x, y, hud.br, hud.bg, hud.bb);
        }
    for (int i = 0; i < 3; i++) {
        int on = i < hud.pips;
        int px0 = hud.x + hud.w + 2 + i * (hud.h + 1);
        for (int y = hud.y; y < hud.y + hud.h; y++)
            for (int x = px0; x < px0 + hud.h; x++)
                paint_px(buf, w, h, x, y, on ? 240 : 50, on ? 200 : 50, on ? 80 : 60);
    }
    return buf;
}
