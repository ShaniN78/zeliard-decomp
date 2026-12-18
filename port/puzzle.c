/* puzzle.c — cave shrine puzzles. See puzzle.h and docs/PUZZLES.md.
 * SDL-free. Rewards are applied to a PuzzleWallet the caller owns; this file
 * never opens a NAME.USR and never writes the 256-byte player record. */
#include "puzzle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- shrines */

typedef struct Shrine {
    int cave;
    const char *map;
    int col, row;
    const char *name;
    int kind;
    int grid;
    uint32_t mask;          /* lights: presses applied to the all-lit board */
    int layout;             /* pipes */
    int seq;                /* sequence table index */
    const char *moves;      /* slide letters, or dial indices */
    PuzzleReward reward;
} Shrine;

static const uint8_t SEQS[][8] = {
    { 0, 1, 2, 3 },
    { 2, 0, 3, 1, 2 },
    { 1, 3, 0, 2, 1, 0 },
};
static const int SEQ_LEN[] = { 4, 5, 6 };

/* Solved when every rot is 0. role: 0 pipe, 1 source, 2 target. */
static const uint8_t PIPE_A_BASE[9] = { 2, 14, 12, 0, 5, 5, 0, 1, 1 };
static const uint8_t PIPE_A_ROLE[9] = { 1, 0, 0, 0, 0, 0, 0, 2, 2 };
static const uint8_t PIPE_A_ROT[9]  = { 1, 1, 2, 0, 1, 1, 0, 1, 2 };
static const uint8_t PIPE_B_BASE[16] = {
    2, 10, 10, 12, 0, 0, 0, 5, 6, 10, 10, 13, 1, 0, 0, 1
};
static const uint8_t PIPE_B_ROLE[16] = {
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 2
};
static const uint8_t PIPE_B_ROT[16] = {
    1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 1
};

#define RWD(g, a, h, m, p, rel, hp, grd) \
    { (g), (a), (h), (m), (p), (rel), (hp), (grd) }

static const Shrine SHRINES[] = {
    { 1, "MP10",  66,  7, "Muralla Shelf",   PZ_LIGHTS, 3, 0x0015, 0, 0, NULL,   RWD(250,  0, 0, 0,  0, 0,  0, 0) },
    { 1, "MP10", 100,  7, "East Shelf",      PZ_SEQUENCE, 0, 0, 0, 0, NULL,      RWD(0,    5, 1, 0, -1, 0,  0, 0) },
    { 2, "MP20",  89, 44, "First Key Alcove", PZ_PIPES, 3, 0, 0, 0, NULL,        RWD(400,  0, 0, 0,  1, 0,  0, 0) },
    { 2, "MP20", 149, 44, "Second Key Alcove", PZ_DIALS, 3, 0, 0, 0, "120",      RWD(0,   10, 0, 1, -1, 0,  0, 0) },
    { 3, "MP30",  70,  7, "Gallery Seal",    PZ_LIGHTS, 4, 0x0A55, 0, 0, NULL,   RWD(600,  0, 0, 0, -1, 0,  0, 0) },
    { 3, "MP30", 140, 42, "Row Shelf",       PZ_SLIDE, 3, 0, 0, 0, "LURD",       RWD(0,   15, 0, 0,  3, 0,  0, 0) },
    { 4, "MP40", 105, 27, "Ice Wait",        PZ_PIPES, 4, 0, 1, 0, NULL,         RWD(800,  0, 1, 0, -1, 0,  0, 0) },
    { 4, "MP40",  86, 22, "Helada Mouth",    PZ_SEQUENCE, 0, 0, 0, 1, NULL,      RWD(1000, 0, 1, 0, -1, 1, 10, 1) },
    { 5, "MP50",  94, 11, "Tumba West",      PZ_SLIDE, 3, 0, 0, 0, "ULULDR",     RWD(0,   20, 0, 0,  6, 0,  0, 0) },
    { 5, "MP50", 131, 10, "Tumba East",      PZ_LIGHTS, 3, 0x002A, 0, 0, NULL,   RWD(1200, 0, 0, 1, -1, 0,  0, 0) },
    { 6, "MP60", 315, 49, "Dorado Mouth",    PZ_DIALS, 4, 0, 0, 0, "0121",       RWD(0,   30, 1, 0, -1, 2, 10, 1) },
    { 6, "MP61",  31,  6, "Dorado Deep",     PZ_PIPES, 3, 0, 0, 0, NULL,         RWD(1500, 0, 0, 0,  1, 0,  0, 0) },
    { 7, "MP70",   1, 22, "Caliente Ledge",  PZ_SEQUENCE, 0, 0, 0, 2, NULL,      RWD(2000, 0, 1, 1, -1, 0,  0, 0) },
    { 7, "MP70", 152,  7, "Spitter Rope",    PZ_SLIDE, 3, 0, 0, 0, "LURDLU",     RWD(0,   40, 0, 0, -1, 3, 10, 1) },
    { 8, "MP80", 111, 21, "Pureza Mouth",    PZ_LIGHTS, 4, 0x1117, 0, 0, NULL,   RWD(3000, 0, 0, 0,  3, 0,  0, 0) },
    { 8, "MP81", 123,  6, "Alguien Gate",    PZ_PIPES, 4, 0, 1, 0, NULL,         RWD(2500,50, 1, 0, -1, 4, 20, 1) },
};

static const int NSHR = (int)(sizeof SHRINES / sizeof SHRINES[0]);

static int shr_ok(int id) { return id >= 0 && id < NSHR; }

int puzzle_shrine_count(void) { return NSHR; }
int puzzle_shrine_cave(int id) { return shr_ok(id) ? SHRINES[id].cave : 0; }
const char *puzzle_shrine_map(int id) { return shr_ok(id) ? SHRINES[id].map : ""; }
const char *puzzle_shrine_name(int id) { return shr_ok(id) ? SHRINES[id].name : ""; }
int puzzle_shrine_col(int id) { return shr_ok(id) ? SHRINES[id].col : 0; }
int puzzle_shrine_row(int id) { return shr_ok(id) ? SHRINES[id].row : 0; }
int puzzle_shrine_kind(int id) { return shr_ok(id) ? SHRINES[id].kind : 0; }

int puzzle_shrine_reward(int id, PuzzleReward *out)
{
    if (!shr_ok(id) || !out) return 0;
    *out = SHRINES[id].reward;
    return 1;
}

int puzzle_shrines_in_cave(int cave)
{
    int n = 0;
    for (int i = 0; i < NSHR; i++) if (SHRINES[i].cave == cave) n++;
    return n;
}

const char *puzzle_kind_name(int kind)
{
    switch (kind) {
    case PZ_LIGHTS:   return "Rune Lights";
    case PZ_PIPES:    return "Crystal Circuit";
    case PZ_SEQUENCE: return "Elemental Sequence";
    case PZ_SLIDE:    return "Sliding Seal";
    case PZ_DIALS:    return "Weighted Dials";
    default:          return "?";
    }
}

const char *puzzle_relic_name(int relic)
{
    switch (relic) {
    case 1: return "Seal of Embers";
    case 2: return "Seal of Frost";
    case 3: return "Seal of Gale";
    case 4: return "Seal of Stone";
    default: return "";
    }
}

/* --------------------------------------------------------------- distance */

int puzzle_dist(int a, int b, int mod)
{
    int d = a - b;
    if (d < 0) d = -d;
    if (mod > 1 && d > mod - d) d = mod - d;
    return d;
}

int puzzle_delta(int from, int to, int mod)
{
    int d = to - from;
    if (mod > 1) {
        if (d > mod / 2) d -= mod;
        if (d < -(mod / 2)) d += mod;
    }
    return d;
}

static int shrine_at(const char *map, int col, int row, int map_w, int radius)
{
    if (!map || !map[0] || radius < 0) return -1;
    int best = -1, best_d = radius + 1;
    for (int i = 0; i < NSHR; i++) {
        if (strcmp(SHRINES[i].map, map) != 0) continue;
        int dc = puzzle_dist(col, SHRINES[i].col, map_w);
        int dr = puzzle_dist(row, SHRINES[i].row, 64);
        int d = dc > dr ? dc : dr;
        if (d < best_d || (d == best_d && (best < 0 || i < best))) {
            best = i;
            best_d = d;
        }
    }
    return best_d <= radius ? best : -1;
}

int puzzle_near(const char *map, int col, int row, int map_w, int radius)
{
    return shrine_at(map, col, row, map_w, radius);
}

/* ----------------------------------------------------------------- lights */

void puzzle_lights_press(uint32_t *bits, int n, int x, int y)
{
    if (!bits || n < 1 || n > 4 || x < 0 || y < 0 || x >= n || y >= n) return;
    const int dx[5] = { 0, -1, 1, 0, 0 };
    const int dy[5] = { 0, 0, 0, -1, 1 };
    for (int k = 0; k < 5; k++) {
        int cx = x + dx[k], cy = y + dy[k];
        if (cx < 0 || cy < 0 || cx >= n || cy >= n) continue;
        *bits ^= 1u << (cy * n + cx);
    }
}

int puzzle_lights_clear(uint32_t bits, int n)
{
    if (n < 1 || n > 4 || n * n >= 31) return 0;
    uint32_t full = (1u << (n * n)) - 1u;
    return bits == full;
}

/* Light-chase over GF(2): try every first-row press, then press under each
 * lit cell. The seals we hand out are scrambles of the all-lit board, so a
 * solution exists; the search finds one. */
int puzzle_lights_solve(uint32_t bits, int n, uint32_t *presses)
{
    if (n < 1 || n > 4 || n * n >= 31) return 0;
    uint32_t full = (1u << (n * n)) - 1u;
    uint32_t delta = bits ^ full;
    for (uint32_t fr = 0; fr < (1u << n); fr++) {
        uint32_t b = delta, press = 0;
        for (int x = 0; x < n; x++) if (fr & (1u << x)) {
            puzzle_lights_press(&b, n, x, 0);
            press |= 1u << x;
        }
        for (int y = 1; y < n; y++)
            for (int x = 0; x < n; x++)
                if (b & (1u << ((y - 1) * n + x))) {
                    puzzle_lights_press(&b, n, x, y);
                    press |= 1u << (y * n + x);
                }
        if (b == 0) {
            if (presses) *presses = press;
            return 1;
        }
    }
    return 0;
}

static void lights_scramble(uint32_t *bits, int n, uint32_t mask)
{
    uint32_t full = (1u << (n * n)) - 1u;
    *bits = full;
    for (int i = 0; i < n * n; i++)
        if (mask & (1u << i)) puzzle_lights_press(bits, n, i % n, i / n);
}

/* ------------------------------------------------------------------ pipes */

uint8_t puzzle_pipe_mask(uint8_t base, int rot)
{
    uint8_t m = base;
    for (int i = 0; i < (rot & 3); i++) {
        uint8_t n = 0;
        if (m & 1) n |= 2;
        if (m & 2) n |= 4;
        if (m & 4) n |= 8;
        if (m & 8) n |= 1;
        m = n;
    }
    return m;
}

int puzzle_pipes_linked(const uint8_t *base, const uint8_t *rot, const uint8_t *role, int n)
{
    if (!base || !rot || !role || n < 1 || n > 4) return 0;
    int cells = n * n;
    uint8_t m[16];
    int targets = 0, src = -1;
    for (int i = 0; i < cells; i++) {
        m[i] = puzzle_pipe_mask(base[i], rot[i]);
        if (role[i] == PZ_TGT) targets++;
        if (role[i] == PZ_SRC && src < 0) src = i;
    }
    if (src < 0 || targets <= 0) return 0;
    uint8_t seen[16];
    memset(seen, 0, sizeof seen);
    int stack[16], sp = 0, got = 0;
    stack[sp++] = src;
    seen[src] = 1;
    const int bit[4] = { 1, 2, 4, 8 };
    const int opp[4] = { 4, 8, 1, 2 };
    const int dx[4] = { 0, 1, 0, -1 };
    const int dy[4] = { -1, 0, 1, 0 };
    while (sp) {
        int i = stack[--sp];
        int x = i % n, y = i / n;
        for (int d = 0; d < 4; d++) {
            if (!(m[i] & bit[d])) continue;
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || ny < 0 || nx >= n || ny >= n) continue;
            int j = ny * n + nx;
            if (seen[j] || !(m[j] & opp[d])) continue;
            seen[j] = 1;
            if (role[j] == PZ_TGT) got++;
            stack[sp++] = j;
        }
    }
    return got == targets;
}

/* ------------------------------------------------------------------ slide */

int puzzle_slide_push(uint8_t *tile, int dir)
{
    if (!tile || dir < 0 || dir > 3) return 0;
    int e = -1;
    for (int i = 0; i < 9; i++) if (tile[i] == 0) e = i;
    if (e < 0) return 0;
    int x = e % 3, y = e / 3, nx = x, ny = y;
    if (dir == 0) ny--;
    else if (dir == 1) nx++;
    else if (dir == 2) ny++;
    else nx--;
    if (nx < 0 || ny < 0 || nx > 2 || ny > 2) return 0;
    int j = ny * 3 + nx;
    uint8_t t = tile[e];
    tile[e] = tile[j];
    tile[j] = t;
    return 1;
}

int puzzle_slide_clear(const uint8_t *tile)
{
    if (!tile) return 0;
    for (int i = 0; i < 8; i++) if (tile[i] != (uint8_t)(i + 1)) return 0;
    return tile[8] == 0;
}

static void slide_load(uint8_t *tile, const char *moves)
{
    for (int i = 0; i < 8; i++) tile[i] = (uint8_t)(i + 1);
    tile[8] = 0;
    if (!moves) return;
    for (const char *p = moves; *p; p++) {
        int d = *p == 'U' ? 0 : *p == 'R' ? 1 : *p == 'D' ? 2 : *p == 'L' ? 3 : -1;
        if (d >= 0) puzzle_slide_push(tile, d);
    }
}

/* ------------------------------------------------------------------ dials */

void puzzle_dial_turn(uint8_t *dial, int n, int i)
{
    if (!dial || n < 1 || n > 4 || i < 0 || i >= n) return;
    dial[i] = (uint8_t)((dial[i] + 1) & 3);
    if (i > 0) dial[i - 1] = (uint8_t)((dial[i - 1] + 1) & 3);
    if (i + 1 < n) dial[i + 1] = (uint8_t)((dial[i + 1] + 1) & 3);
}

int puzzle_dials_clear(const uint8_t *dial, int n)
{
    if (!dial || n < 1 || n > 4) return 0;
    for (int i = 0; i < n; i++) if (dial[i] & 3) return 0;
    return 1;
}

static void dial_load(uint8_t *dial, int n, const char *moves)
{
    memset(dial, 0, 4);
    if (!moves) return;
    for (const char *p = moves; *p; p++)
        if (*p >= '0' && *p < '0' + n) puzzle_dial_turn(dial, n, *p - '0');
}

/* --------------------------------------------------------------- session */

static void copy_pipe(PuzzleSession *s, int layout)
{
    const uint8_t *base = layout ? PIPE_B_BASE : PIPE_A_BASE;
    const uint8_t *role = layout ? PIPE_B_ROLE : PIPE_A_ROLE;
    const uint8_t *rot  = layout ? PIPE_B_ROT  : PIPE_A_ROT;
    int n = layout ? 16 : 9;
    memset(s->base, 0, sizeof s->base);
    memset(s->role, 0, sizeof s->role);
    memset(s->rot, 0, sizeof s->rot);
    memset(s->rot0, 0, sizeof s->rot0);
    memcpy(s->base, base, (size_t)n);
    memcpy(s->role, role, (size_t)n);
    memcpy(s->rot, rot, (size_t)n);
    memcpy(s->rot0, rot, (size_t)n);
}

static void guard_begin(PuzzleSession *s)
{
    s->phase = PZ_PHASE_GUARD;
    s->g_max = 20;
    s->p_max = 10;
    s->g_hp = s->g_max;
    s->p_hp = s->p_max;
    s->g_turn = 0;
    s->g_focus = 0;
    s->g_last = 0;
    s->g_intent = PZ_G_STRIKE;
    s->cx = 0;
    snprintf(s->note, sizeof s->note, "A shrine guardian wakes.");
}

static int claim_reward(PuzzleSession *s, PuzzleSide *side, PuzzleWallet *w)
{
    if (!s || !shr_ok(s->id) || !w) return 0;
    uint32_t bit = 1u << s->id;
    if (side && (side->solved & bit)) return 0;
    const PuzzleReward *r = &SHRINES[s->id].reward;
    uint32_t gold = w->gold + (uint32_t)(r->gold > 0 ? r->gold : 0);
    if (r->potion >= 0 && r->potion <= 6) {
        int slot = -1;
        for (int i = 0; i < 5; i++) if (w->potions[i] == 0) { slot = i; break; }
        if (slot >= 0) w->potions[slot] = (uint8_t)(r->potion + 1);
        else gold += PUZZLE_BAG_GOLD;
    }
    if (gold > 0xFFFFFFu) gold = 0xFFFFFFu;
    w->gold = gold;
    unsigned al = (unsigned)w->almas + (unsigned)(r->almas > 0 ? r->almas : 0);
    if (al > 65535u) al = 65535u;
    w->almas = (uint16_t)al;
    if (r->hp_bonus > 0) {
        unsigned m = (unsigned)w->max_hp + (unsigned)r->hp_bonus;
        if (m > 9999u) m = 9999u;
        w->max_hp = (uint16_t)m;
    }
    if (r->heal) w->hp = w->max_hp;
    if (w->hp > w->max_hp) w->hp = w->max_hp;
    if (r->mp) {
        for (int i = 0; i < 7; i++) w->magic_count[i] = w->magic_max[i];
    }
    if (side) {
        side->solved |= bit;
        if (r->relic > 0 && r->relic < 31) side->relics |= 1u << r->relic;
        side->dirty = 1;
    }
    s->claimed = 1;
    s->phase = PZ_PHASE_BANNER;
    snprintf(s->note, sizeof s->note, "SEAL OPEN  +%dG  +%d ALMAS%s%s",
             r->gold > 0 ? r->gold : 0, r->almas > 0 ? r->almas : 0,
             r->relic ? "\n" : "", r->relic ? puzzle_relic_name(r->relic) : "");
    return 1;
}

static int on_solved(PuzzleSession *s, PuzzleSide *side, PuzzleWallet *w)
{
    if (!shr_ok(s->id)) return PZ_STAY;
    if (SHRINES[s->id].reward.guardian) {
        guard_begin(s);
        return PZ_STAY;
    }
    return claim_reward(s, side, w) ? PZ_CLAIMED : PZ_STAY;
}

static int board_clear(const PuzzleSession *s)
{
    switch (s->kind) {
    case PZ_LIGHTS:   return puzzle_lights_clear(s->bits, s->grid);
    case PZ_PIPES:    return puzzle_pipes_linked(s->base, s->rot, s->role, s->grid);
    case PZ_SLIDE:    return puzzle_slide_clear(s->tile);
    case PZ_DIALS:    return puzzle_dials_clear(s->dial, s->dial_n);
    case PZ_SEQUENCE: return s->seq_len > 0 && s->seq_pos >= s->seq_len;
    default:          return 0;
    }
}

int puzzle_finish_board(PuzzleSession *s, PuzzleSide *side, PuzzleWallet *w)
{
    if (!s || !s->open) return PZ_STAY;
    if (s->phase != PZ_PHASE_PLAY && s->phase != PZ_PHASE_WATCH) return PZ_STAY;
    if (!board_clear(s)) return PZ_STAY;
    return on_solved(s, side, w);
}

static void session_reset(PuzzleSession *s)
{
    if (!s || !s->open) return;
    if (s->phase == PZ_PHASE_BANNER || s->phase == PZ_PHASE_DONE) return;
    if (s->phase == PZ_PHASE_GUARD) {
        s->g_hp = s->g_max;
        s->p_hp = s->p_max;
        s->g_turn = 0;
        s->g_focus = 0;
        s->g_last = 0;
        s->g_intent = PZ_G_STRIKE;
        s->cx = 0;
        snprintf(s->note, sizeof s->note, "The guardian recovers.");
        return;
    }
    s->bits = s->bits0;
    memcpy(s->rot, s->rot0, sizeof s->rot);
    memcpy(s->tile, s->tile0, sizeof s->tile);
    memcpy(s->dial, s->dial0, sizeof s->dial);
    s->seq_pos = 0;
    s->seq_at = 0;
    s->seq_blink = 0;
    s->cx = s->cy = 0;
    if (s->kind == PZ_SEQUENCE) s->phase = PZ_PHASE_WATCH;
    s->note[0] = 0;
}

void puzzle_open(PuzzleSession *s, int id, const PuzzleSide *side)
{
    if (!s) return;
    memset(s, 0, sizeof *s);
    if (!shr_ok(id)) return;
    const Shrine *sh = &SHRINES[id];
    s->open = 1;
    s->id = id;
    s->kind = sh->kind;
    s->grid = sh->grid > 0 ? sh->grid : 3;
    if (side && (side->solved & (1u << id))) {
        s->phase = PZ_PHASE_DONE;
        s->claimed = 1;
        snprintf(s->note, sizeof s->note, "ALREADY OPEN");
        return;
    }
    switch (sh->kind) {
    case PZ_LIGHTS:
        s->grid = sh->grid;
        lights_scramble(&s->bits, s->grid, sh->mask);
        s->bits0 = s->bits;
        s->phase = PZ_PHASE_PLAY;
        break;
    case PZ_PIPES:
        s->grid = sh->layout ? 4 : 3;
        copy_pipe(s, sh->layout);
        s->phase = PZ_PHASE_PLAY;
        break;
    case PZ_SEQUENCE: {
        int si = sh->seq;
        if (si < 0 || si > 2) si = 0;
        s->seq_len = SEQ_LEN[si];
        memcpy(s->seq, SEQS[si], (size_t)s->seq_len);
        s->phase = PZ_PHASE_WATCH;
        break;
    }
    case PZ_SLIDE:
        slide_load(s->tile, sh->moves);
        memcpy(s->tile0, s->tile, sizeof s->tile0);
        s->phase = PZ_PHASE_PLAY;
        break;
    case PZ_DIALS:
        s->dial_n = sh->grid >= 3 && sh->grid <= 4 ? sh->grid : 3;
        dial_load(s->dial, s->dial_n, sh->moves);
        memcpy(s->dial0, s->dial, sizeof s->dial0);
        s->phase = PZ_PHASE_PLAY;
        break;
    default:
        s->open = 0;
        break;
    }
}

void puzzle_tick(PuzzleSession *s)
{
    if (!s || !s->open || s->phase != PZ_PHASE_WATCH) return;
    s->seq_blink++;
    if (s->seq_blink >= 28) {
        s->seq_blink = 0;
        s->seq_at++;
        if (s->seq_at >= s->seq_len) {
            s->phase = PZ_PHASE_PLAY;
            s->seq_pos = 0;
            s->cx = 0;
        }
    }
}

static int guard_act(PuzzleSession *s, int action, PuzzleSide *side, PuzzleWallet *w)
{
    if (action < PZ_STRIKE || action > PZ_FOCUS) action = s->cx;
    if (action < PZ_STRIKE || action > PZ_FOCUS) action = PZ_STRIKE;
    int incoming = s->g_intent == PZ_G_REST ? 0 : s->g_intent == PZ_G_STRIKE ? 2 : 4;
    int deal = 0;
    if (action == PZ_GUARD) incoming = incoming ? 1 : 0;
    if (action == PZ_STRIKE) {
        deal = s->g_focus ? 6 : 3;
        s->g_focus = 0;
    } else if (action == PZ_FOCUS) {
        s->g_focus = 1;
    }
    s->g_last = action;
    s->g_hp -= deal;
    s->p_hp -= incoming;
    if (s->g_hp <= 0) {
        s->g_hp = 0;
        if (s->p_hp < 0) s->p_hp = 0;
        return claim_reward(s, side, w) ? PZ_CLAIMED : PZ_STAY;
    }
    if (s->p_hp <= 0) {
        s->p_hp = s->p_max;
        s->g_focus = 0;
        snprintf(s->note, sizeof s->note, "You stagger. The seal holds.");
    } else {
        const char *you = action == PZ_STRIKE ? "STRIKE" : action == PZ_GUARD ? "GUARD" : "FOCUS";
        const char *it = s->g_intent == PZ_G_REST ? "RESTS" : s->g_intent == PZ_G_HEAVY ? "SLAMS" : "STRIKES";
        snprintf(s->note, sizeof s->note, "You %s. The guardian %s.", you, it);
    }
    s->g_turn++;
    s->g_intent = s->g_turn % 3 == 0 ? PZ_G_STRIKE : s->g_turn % 3 == 1 ? PZ_G_REST : PZ_G_HEAVY;
    return PZ_STAY;
}

static void move_cursor(PuzzleSession *s, int in, int xmax, int ymax)
{
    if (in == PZ_LEFT && s->cx > 0) s->cx--;
    if (in == PZ_RIGHT && s->cx + 1 < xmax) s->cx++;
    if (in == PZ_UP && s->cy > 0) s->cy--;
    if (in == PZ_DOWN && s->cy + 1 < ymax) s->cy++;
}

int puzzle_input(PuzzleSession *s, int in, PuzzleSide *side, PuzzleWallet *w)
{
    if (!s || !s->open) return PZ_STAY;
    if (in == PZ_CANCEL) {
        int claimed = s->claimed;
        s->open = 0;
        return claimed ? PZ_CLAIMED : PZ_CLOSED;
    }
    if (s->phase == PZ_PHASE_DONE) {
        if (in == PZ_CONFIRM) { s->open = 0; return PZ_CLOSED; }
        return PZ_STAY;
    }
    if (s->phase == PZ_PHASE_BANNER) {
        if (in == PZ_CONFIRM) { s->open = 0; return PZ_CLAIMED; }
        return PZ_STAY;
    }
    if (in == PZ_RESET) { session_reset(s); return PZ_STAY; }
    if (s->phase == PZ_PHASE_WATCH) {
        if (in == PZ_CONFIRM) {
            s->phase = PZ_PHASE_PLAY;
            s->seq_pos = 0;
            s->cx = 0;
        }
        return PZ_STAY;
    }
    if (s->phase == PZ_PHASE_GUARD) {
        if (in == PZ_LEFT && s->cx > 0) s->cx--;
        if (in == PZ_RIGHT && s->cx < 2) s->cx++;
        if (in == PZ_CONFIRM) return guard_act(s, s->cx, side, w);
        return PZ_STAY;
    }
    if (s->kind == PZ_SLIDE) {
        int dir = in == PZ_UP ? 0 : in == PZ_RIGHT ? 1 : in == PZ_DOWN ? 2 : in == PZ_LEFT ? 3 : -1;
        if (dir >= 0) puzzle_slide_push(s->tile, dir);
        if (board_clear(s)) return on_solved(s, side, w);
        return PZ_STAY;
    }
    if (s->kind == PZ_SEQUENCE) {
        move_cursor(s, in, 4, 1);
        if (in == PZ_CONFIRM) {
            int elem = s->cx & 3;
            if (elem == s->seq[s->seq_pos]) {
                s->seq_pos++;
                if (s->seq_pos >= s->seq_len) return on_solved(s, side, w);
            } else {
                s->seq_pos = 0;
                s->seq_at = 0;
                s->seq_blink = 0;
                s->phase = PZ_PHASE_WATCH;
                snprintf(s->note, sizeof s->note, "The shrine shows the runes again.");
            }
        }
        return PZ_STAY;
    }
    if (s->kind == PZ_DIALS) {
        move_cursor(s, in, s->dial_n, 1);
        if (in == PZ_CONFIRM) puzzle_dial_turn(s->dial, s->dial_n, s->cx);
        if (board_clear(s)) return on_solved(s, side, w);
        return PZ_STAY;
    }
    if (s->kind == PZ_PIPES) {
        move_cursor(s, in, s->grid, s->grid);
        if (in == PZ_CONFIRM) {
            int i = s->cy * s->grid + s->cx;
            if (i >= 0 && i < 16 && s->base[i]) s->rot[i] = (uint8_t)((s->rot[i] + 1) & 3);
        }
        if (board_clear(s)) return on_solved(s, side, w);
        return PZ_STAY;
    }
    /* lights */
    move_cursor(s, in, s->grid, s->grid);
    if (in == PZ_CONFIRM) puzzle_lights_press(&s->bits, s->grid, s->cx, s->cy);
    if (board_clear(s)) return on_solved(s, side, w);
    return PZ_STAY;
}

/* -------------------------------------------------------------- side file */

void puzzle_side_init(PuzzleSide *s, const char *ini_path)
{
    if (!s) return;
    memset(s, 0, sizeof *s);
    if (!ini_path || !ini_path[0]) {
        snprintf(s->path, sizeof s->path, "zeliard-puzzles.dat");
        return;
    }
    snprintf(s->path, sizeof s->path, "%s", ini_path);
    char *slash = strrchr(s->path, '/');
#ifdef _WIN32
    char *bslash = strrchr(s->path, '\\');
    if (bslash > slash) slash = bslash;
#endif
    if (!slash) {
        snprintf(s->path, sizeof s->path, "zeliard-puzzles.dat");
        return;
    }
    size_t used = (size_t)(slash + 1 - s->path);
    snprintf(slash + 1, sizeof s->path - used, "zeliard-puzzles.dat");
}

int puzzle_side_load(PuzzleSide *s)
{
    if (!s || !s->path[0]) return -1;
    FILE *f = fopen(s->path, "r");
    if (!f) return 0;
    char line[128];
    if (!fgets(line, sizeof line, f) || strncmp(line, "ZELPUZ1", 7) != 0) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof line, f)) {
        unsigned a;
        if (sscanf(line, "s %u", &a) == 1 && a < PUZZLE_MAX) s->solved |= 1u << a;
        else if (sscanf(line, "relic %u", &a) == 1 && a < 31) s->relics |= 1u << a;
    }
    fclose(f);
    s->dirty = 0;
    return 0;
}

int puzzle_side_save(const PuzzleSide *s)
{
    if (!s || !s->path[0]) return -1;
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", s->path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "ZELPUZ1\n");
    fprintf(f, "# cave puzzle shrines - not a NAME.USR, zeliard-rpg.dat, or zeliard-bounties.dat\n");
    for (int i = 0; i < PUZZLE_MAX; i++)
        if (s->solved & (1u << i)) fprintf(f, "s %d\n", i);
    for (int i = 1; i < 31; i++)
        if (s->relics & (1u << i)) fprintf(f, "relic %d\n", i);
    if (fclose(f)) { remove(tmp); return -1; }
    if (rename(tmp, s->path)) { remove(tmp); return -1; }
    return 0;
}

/* ------------------------------------------------------------------ paint */

static const uint8_t *glyph_rows(unsigned ch)
{
    static const uint8_t DIGIT[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    };
    static const uint8_t UPPER[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x01,0x01,0x01,0x01,0x11,0x11,0x0E},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    };
    static const uint8_t LB[7] = {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
    static const uint8_t RB[7] = {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
    static const uint8_t PLUS[7] = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const uint8_t MINUS[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t DOT[7] = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    if (ch >= '0' && ch <= '9') return DIGIT[ch - '0'];
    if (ch >= 'a' && ch <= 'z') ch = (unsigned)(ch - 'a' + 'A');
    if (ch >= 'A' && ch <= 'Z') return UPPER[ch - 'A'];
    if (ch == '[') return LB;
    if (ch == ']') return RB;
    if (ch == '+') return PLUS;
    if (ch == '-') return MINUS;
    if (ch == '.') return DOT;
    return NULL;
}

static void put_px(uint8_t *rgb, int w, int h, int x, int y, int r, int g, int b,
                   int vx, int vy, int vw, int vh)
{
    if (x < vx || y < vy || x >= vx + vw || y >= vy + vh) return;
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    uint8_t *p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
}

static void fill_box(uint8_t *rgb, int w, int h, int x, int y, int rw, int rh,
                     int r, int g, int b, int vx, int vy, int vw, int vh)
{
    for (int yy = 0; yy < rh; yy++)
        for (int xx = 0; xx < rw; xx++)
            put_px(rgb, w, h, x + xx, y + yy, r, g, b, vx, vy, vw, vh);
}

static int draw_text(uint8_t *rgb, int w, int h, int x, int y, const char *s,
                     int scale, int r, int g, int b, int vx, int vy, int vw, int vh)
{
    if (!s || scale < 1) return x;
    int cx = x;
    for (const char *p = s; *p; p++) {
        if (*p == '\n') { cx = x; y += 9 * scale; continue; }
        if (*p == ' ') { cx += 4 * scale; continue; }
        const uint8_t *gl = glyph_rows((unsigned char)*p);
        if (!gl) { cx += 6 * scale; continue; }
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (gl[row] & (0x10 >> col))
                    fill_box(rgb, w, h, cx + col * scale, y + row * scale, scale, scale,
                             r, g, b, vx, vy, vw, vh);
        cx += 6 * scale;
    }
    return cx;
}

static const int ELEM_C[4][3] = {
    { 220, 64, 36 }, { 120, 210, 255 }, { 150, 220, 80 }, { 196, 140, 64 }
};
static const char *ELEM_N[4] = { "FIRE", "ICE", "WIND", "EARTH" };

static void draw_diamond(uint8_t *rgb, int w, int h, int cx, int cy, int rad,
                         int r, int g, int b, int vx, int vy, int vw, int vh)
{
    for (int y = -rad; y <= rad; y++) {
        int span = rad - (y < 0 ? -y : y);
        for (int x = -span; x <= span; x++)
            put_px(rgb, w, h, cx + x, cy + y, r, g, b, vx, vy, vw, vh);
    }
}

static void draw_lights(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                        int vx, int vy, int vw, int vh)
{
    int n = s->grid;
    int cell = n <= 3 ? 22 : 16;
    int gap = 4;
    int gw = n * cell + (n - 1) * gap;
    int x0 = vx + (vw - gw) / 2;
    int y0 = vy + 40;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int on = (s->bits >> (y * n + x)) & 1;
            int px = x0 + x * (cell + gap);
            int py = y0 + y * (cell + gap);
            int sel = s->cx == x && s->cy == y;
            fill_box(rgb, w, h, px - 1, py - 1, cell + 2, cell + 2,
                     sel ? 240 : 70, sel ? 200 : 60, sel ? 80 : 40, vx, vy, vw, vh);
            fill_box(rgb, w, h, px + 2, py + 2, cell - 4, cell - 4,
                     on ? 90 : 28, on ? 210 : 36, on ? 230 : 58, vx, vy, vw, vh);
        }
}

static void draw_pipes(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                       int vx, int vy, int vw, int vh)
{
    int n = s->grid;
    int cell = n <= 3 ? 26 : 18;
    int gw = n * cell;
    int x0 = vx + (vw - gw) / 2;
    int y0 = vy + 38;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int i = y * n + x;
            int px = x0 + x * cell, py = y0 + y * cell;
            int sel = s->cx == x && s->cy == y;
            fill_box(rgb, w, h, px, py, cell - 1, cell - 1,
                     sel ? 50 : 24, sel ? 44 : 28, sel ? 30 : 48, vx, vy, vw, vh);
            uint8_t m = puzzle_pipe_mask(s->base[i], s->rot[i]);
            int cr = s->role[i] == PZ_SRC ? 80 : s->role[i] == PZ_TGT ? 230 : 180;
            int cg = s->role[i] == PZ_SRC ? 220 : s->role[i] == PZ_TGT ? 180 : 170;
            int cb = s->role[i] == PZ_SRC ? 255 : s->role[i] == PZ_TGT ? 70 : 120;
            int mx = px + cell / 2, my = py + cell / 2;
            if (m & 1) fill_box(rgb, w, h, mx - 2, py + 2, 4, cell / 2 - 2, cr, cg, cb, vx, vy, vw, vh);
            if (m & 4) fill_box(rgb, w, h, mx - 2, my, 4, cell / 2 - 2, cr, cg, cb, vx, vy, vw, vh);
            if (m & 8) fill_box(rgb, w, h, px + 2, my - 2, cell / 2 - 2, 4, cr, cg, cb, vx, vy, vw, vh);
            if (m & 2) fill_box(rgb, w, h, mx, my - 2, cell / 2 - 2, 4, cr, cg, cb, vx, vy, vw, vh);
            fill_box(rgb, w, h, mx - 3, my - 3, 6, 6, cr, cg, cb, vx, vy, vw, vh);
        }
}

static void draw_sequence(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                          int vx, int vy, int vw, int vh)
{
    if (s->phase == PZ_PHASE_WATCH) {
        int show = s->seq_blink < 18 && s->seq_at >= 0 && s->seq_at < s->seq_len;
        if (show) {
            int e = s->seq[s->seq_at] & 3;
            fill_box(rgb, w, h, vx + vw / 2 - 16, vy + 58, 32, 32,
                     ELEM_C[e][0], ELEM_C[e][1], ELEM_C[e][2], vx, vy, vw, vh);
            draw_text(rgb, w, h, vx + vw / 2 - 12, vy + 96, ELEM_N[e], 1,
                      230, 220, 180, vx, vy, vw, vh);
        }
        draw_text(rgb, w, h, vx + 8, vy + vh - 22, "WATCH  ENTER TO ANSWER", 1,
                  180, 180, 160, vx, vy, vw, vh);
        return;
    }
    for (int i = 0; i < 4; i++) {
        int x = vx + 16 + i * 48;
        int y = vy + 70;
        int sel = s->cx == i;
        fill_box(rgb, w, h, x - 2, y - 2, 36, 36, sel ? 240 : 60, sel ? 200 : 50, sel ? 80 : 40,
                 vx, vy, vw, vh);
        fill_box(rgb, w, h, x + 2, y + 2, 28, 28, ELEM_C[i][0], ELEM_C[i][1], ELEM_C[i][2],
                 vx, vy, vw, vh);
        draw_text(rgb, w, h, x, y + 38, ELEM_N[i], 1, 210, 200, 160, vx, vy, vw, vh);
    }
    char prog[16];
    snprintf(prog, sizeof prog, "%d/%d", s->seq_pos, s->seq_len);
    draw_text(rgb, w, h, vx + 8, vy + 48, prog, 1, 220, 210, 140, vx, vy, vw, vh);
}

static void draw_slide(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                       int vx, int vy, int vw, int vh)
{
    int cell = 22, x0 = vx + (vw - 3 * cell) / 2, y0 = vy + 42;
    for (int i = 0; i < 9; i++) {
        int x = x0 + (i % 3) * cell, y = y0 + (i / 3) * cell;
        if (s->tile[i] == 0) {
            fill_box(rgb, w, h, x + 1, y + 1, cell - 3, cell - 3, 18, 16, 32, vx, vy, vw, vh);
            continue;
        }
        fill_box(rgb, w, h, x + 1, y + 1, cell - 3, cell - 3, 70, 78, 120, vx, vy, vw, vh);
        char num[2] = { (char)('0' + s->tile[i]), 0 };
        draw_text(rgb, w, h, x + 7, y + 6, num, 1, 240, 230, 180, vx, vy, vw, vh);
    }
}

static void draw_dials(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                       int vx, int vy, int vw, int vh)
{
    int n = s->dial_n > 0 ? s->dial_n : 3;
    int gap = vw / (n + 1);
    for (int i = 0; i < n; i++) {
        int cx = vx + gap * (i + 1);
        int cy = vy + 78;
        int sel = s->cx == i;
        draw_diamond(rgb, w, h, cx, cy, sel ? 16 : 13,
                     sel ? 230 : 90, sel ? 190 : 80, sel ? 70 : 50, vx, vy, vw, vh);
        int v = s->dial[i] & 3;
        int ox = v == 1 ? 6 : v == 3 ? -6 : 0;
        int oy = v == 0 ? -6 : v == 2 ? 6 : 0;
        fill_box(rgb, w, h, cx + ox - 2, cy + oy - 2, 5, 5, 240, 230, 160, vx, vy, vw, vh);
        char num[2] = { (char)('0' + v), 0 };
        draw_text(rgb, w, h, cx - 3, cy + 18, num, 1, 220, 210, 170, vx, vy, vw, vh);
    }
}

static void draw_guard(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                       int vx, int vy, int vw, int vh)
{
    int pw = s->p_max > 0 ? (vw - 24) * s->p_hp / s->p_max : 0;
    int gw = s->g_max > 0 ? (vw - 24) * s->g_hp / s->g_max : 0;
    if (pw < 0) pw = 0;
    if (gw < 0) gw = 0;
    draw_text(rgb, w, h, vx + 8, vy + 36, "YOU", 1, 180, 220, 160, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx + 8, vy + 48, vw - 16, 8, 30, 24, 24, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx + 8, vy + 48, pw, 8, 80, 200, 90, vx, vy, vw, vh);
    draw_text(rgb, w, h, vx + 8, vy + 62, "GUARDIAN", 1, 230, 140, 110, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx + 8, vy + 74, vw - 16, 8, 30, 24, 24, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx + 8, vy + 74, gw, 8, 210, 70, 50, vx, vy, vw, vh);
    const char *it = s->g_intent == PZ_G_REST ? "IT RESTS" :
                     s->g_intent == PZ_G_HEAVY ? "IT SLAMS" : "IT STRIKES";
    draw_text(rgb, w, h, vx + 8, vy + 90, it, 1, 240, 210, 120, vx, vy, vw, vh);
    if (s->g_focus) draw_text(rgb, w, h, vx + vw - 70, vy + 90, "FOCUS", 1, 140, 210, 255, vx, vy, vw, vh);
    const char *choices[3] = { "STRIKE", "GUARD", "FOCUS" };
    for (int i = 0; i < 3; i++) {
        int x = vx + 12 + i * 70;
        int y = vy + vh - 36;
        if (s->cx == i) fill_box(rgb, w, h, x - 2, y - 2, 64, 14, 240, 190, 70, vx, vy, vw, vh);
        draw_text(rgb, w, h, x, y, choices[i], 1, s->cx == i ? 20 : 220, s->cx == i ? 16 : 200,
                  s->cx == i ? 10 : 150, vx, vy, vw, vh);
    }
}

static void draw_overlay(uint8_t *rgb, int w, int h, const PuzzleSession *s,
                         int vx, int vy, int vw, int vh)
{
    fill_box(rgb, w, h, vx, vy, vw, vh, 12, 14, 28, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx, vy, vw, 2, 212, 170, 64, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx, vy + vh - 2, vw, 2, 212, 170, 64, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx, vy, 2, vh, 212, 170, 64, vx, vy, vw, vh);
    fill_box(rgb, w, h, vx + vw - 2, vy, 2, vh, 212, 170, 64, vx, vy, vw, vh);
    const char *title = shr_ok(s->id) ? SHRINES[s->id].name : "SHRINE";
    draw_text(rgb, w, h, vx + 8, vy + 6, title, 1, 236, 214, 140, vx, vy, vw, vh);
    const char *kind = s->phase == PZ_PHASE_GUARD ? "GUARDIAN" :
                       s->phase == PZ_PHASE_DONE ? "OPEN" : puzzle_kind_name(s->kind);
    draw_text(rgb, w, h, vx + 8, vy + 16, kind, 1, 160, 180, 210, vx, vy, vw, vh);
    if (s->note[0] && (s->phase == PZ_PHASE_BANNER || s->phase == PZ_PHASE_DONE ||
                       s->phase == PZ_PHASE_GUARD || s->phase == PZ_PHASE_WATCH))
        draw_text(rgb, w, h, vx + 8, vy + 28, s->note, 1, 220, 210, 170, vx, vy, vw, vh);
    if (s->phase == PZ_PHASE_BANNER || s->phase == PZ_PHASE_DONE) {
        draw_text(rgb, w, h, vx + 8, vy + vh / 2, s->note, 1, 236, 220, 160, vx, vy, vw, vh);
        draw_text(rgb, w, h, vx + 8, vy + vh - 16, "ENTER CLOSES", 1, 180, 180, 150, vx, vy, vw, vh);
        return;
    }
    if (s->phase == PZ_PHASE_GUARD) {
        draw_guard(rgb, w, h, s, vx, vy, vw, vh);
        return;
    }
    switch (s->kind) {
    case PZ_LIGHTS:   draw_lights(rgb, w, h, s, vx, vy, vw, vh); break;
    case PZ_PIPES:    draw_pipes(rgb, w, h, s, vx, vy, vw, vh); break;
    case PZ_SEQUENCE: draw_sequence(rgb, w, h, s, vx, vy, vw, vh); break;
    case PZ_SLIDE:    draw_slide(rgb, w, h, s, vx, vy, vw, vh); break;
    case PZ_DIALS:    draw_dials(rgb, w, h, s, vx, vy, vw, vh); break;
    default: break;
    }
    if (s->kind != PZ_SEQUENCE || s->phase != PZ_PHASE_WATCH)
        draw_text(rgb, w, h, vx + 6, vy + vh - 12, "ARROWS  ENTER  R RESET  ESC", 1,
                  170, 170, 140, vx, vy, vw, vh);
}

static void draw_marker(uint8_t *rgb, int w, int h, const PuzzleView *v, int id)
{
    int dc = puzzle_delta(v->hero_col, SHRINES[id].col, v->map_w);
    int dr = puzzle_delta(v->hero_row, SHRINES[id].row, 64);
    int cell = v->cell > 0 ? v->cell : 8;
    int cx = v->vx + (v->hero_sx + dc) * cell + cell / 2;
    int cy = v->vy + (v->hero_sy + dr) * cell + cell / 2;
    int solved = v->side && (v->side->solved & (1u << id));
    int pulse = (v->frame / 6) & 7;
    int glow = 150 + (pulse < 4 ? pulse : 7 - pulse) * 18;
    int rad = cell >= 16 ? 5 : 3;
    if (solved) draw_diamond(rgb, w, h, cx, cy, rad, 180, 150, 60, v->vx, v->vy, v->vw, v->vh);
    else draw_diamond(rgb, w, h, cx, cy, rad, glow / 3, glow, glow, v->vx, v->vy, v->vw, v->vh);
}

const uint8_t *puzzle_paint(const uint8_t *rgb, int w, int h, const PuzzleView *v)
{
    if (!rgb || !v || !v->enabled || w < 1 || h < 1) return rgb;
    if (v->vw < 8 || v->vh < 8) return rgb;
    int open = v->session && v->session->open;
    int near = -1, any = 0;
    if (v->map && v->map[0]) {
        near = shrine_at(v->map, v->hero_col, v->hero_row, v->map_w, PUZZLE_NEAR);
        for (int i = 0; i < NSHR; i++) {
            if (strcmp(SHRINES[i].map, v->map) != 0) continue;
            int dc = puzzle_dist(v->hero_col, SHRINES[i].col, v->map_w);
            int dr = puzzle_dist(v->hero_row, SHRINES[i].row, 64);
            if ((dc > dr ? dc : dr) <= PUZZLE_MARK) any = 1;
        }
    }
    if (!open && !any) return rgb;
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
    if (open) {
        draw_overlay(buf, w, h, v->session, v->vx, v->vy, v->vw, v->vh);
        return buf;
    }
    for (int i = 0; i < NSHR; i++) {
        if (!v->map || strcmp(SHRINES[i].map, v->map) != 0) continue;
        int dc = puzzle_dist(v->hero_col, SHRINES[i].col, v->map_w);
        int dr = puzzle_dist(v->hero_row, SHRINES[i].row, 64);
        if ((dc > dr ? dc : dr) <= PUZZLE_MARK) draw_marker(buf, w, h, v, i);
    }
    if (near >= 0) {
        char line[32];
        const char *key = v->key_name && v->key_name[0] ? v->key_name : "E";
        snprintf(line, sizeof line, "[%.8s] EXAMINE", key);
        draw_text(buf, w, h, v->vx + 6, v->vy + 4, line, 1, 236, 210, 120,
                  v->vx, v->vy, v->vw, v->vh);
    }
    return buf;
}
