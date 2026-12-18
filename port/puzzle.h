/* puzzle.h — opt-in full-screen cave shrines.
 *
 * cave_puzzles defaults off. While it is off, nothing here runs: the cavern
 * simulation, the 256-byte NAME.USR record, and the headless framebuffer stay
 * as they were. Solved seals and claimed rewards live in zeliard-puzzles.dat
 * beside zeliard.ini, never in NAME.USR, zeliard-rpg.dat, or zeliard-bounties.dat.
 *
 * The overlay is drawn into the zoom crop (present_overlay_rect) after parallax
 * compositing, so zoom=1 still shows the whole puzzle. */
#ifndef ZEL_PUZZLE_H
#define ZEL_PUZZLE_H
#include <stddef.h>
#include <stdint.h>

#define PUZZLE_MAX   32
#define PUZZLE_NEAR  1          /* chebyshev cells: [E] Examine */
#define PUZZLE_MARK  8          /* chebyshev cells: the rune marker */
#define PUZZLE_BAG_GOLD 150     /* gold instead of a potion when the bag is full */

enum {
    PZ_LIGHTS = 1,
    PZ_PIPES,
    PZ_SEQUENCE,
    PZ_SLIDE,
    PZ_DIALS
};

enum {
    PZ_UP = 0, PZ_DOWN, PZ_LEFT, PZ_RIGHT,
    PZ_CONFIRM, PZ_RESET, PZ_CANCEL
};

enum { PZ_STAY = 0, PZ_CLOSED = 1, PZ_CLAIMED = 2 };

enum {
    PZ_PHASE_PLAY = 0,
    PZ_PHASE_WATCH,
    PZ_PHASE_GUARD,
    PZ_PHASE_BANNER,
    PZ_PHASE_DONE
};

enum { PZ_STRIKE = 0, PZ_GUARD, PZ_FOCUS };
enum { PZ_G_STRIKE = 0, PZ_G_REST, PZ_G_HEAVY };

enum { PZ_PIPE = 0, PZ_SRC = 1, PZ_TGT = 2 };

typedef struct PuzzleReward {
    int gold;
    int almas;
    int heal;           /* 1 = fill HP after any max-HP bonus */
    int mp;             /* 1 = every spell's charges filled to its max */
    int potion;         /* -1 none, else a drug id 0..6 (never the feather) */
    int relic;          /* 0 none, else 1..4 */
    int hp_bonus;       /* added to max HP once, on a guardian victory */
    int guardian;
} PuzzleReward;

typedef struct PuzzleWallet {
    uint32_t gold;
    uint16_t almas, hp, max_hp;
    uint8_t  magic_count[7];
    uint8_t  magic_max[7];
    uint8_t  potions[5];    /* 0 empty, else drug id + 1, the page's [A6] slots */
} PuzzleWallet;

typedef struct PuzzleSide {
    char     path[1024];
    uint32_t solved;        /* bit id set once the reward is claimed */
    uint32_t relics;
    int      dirty;
} PuzzleSide;

typedef struct PuzzleSession {
    int open;
    int id;
    int kind;
    int phase;
    int cx, cy;
    int grid;
    uint32_t bits, bits0;
    uint8_t base[16];
    uint8_t rot[16];
    uint8_t rot0[16];
    uint8_t role[16];
    uint8_t seq[8];
    int seq_len, seq_at, seq_pos, seq_blink;
    uint8_t tile[9], tile0[9];
    uint8_t dial[4], dial0[4];
    int dial_n;
    int g_hp, p_hp, g_max, p_max;
    int g_intent, g_turn, g_focus, g_last;
    int claimed;
    char note[160];
} PuzzleSession;

typedef struct PuzzleView {
    int enabled;
    const PuzzleSession *session;
    const PuzzleSide *side;
    const char *map;
    int map_w;
    int hero_col, hero_row;
    int hero_sx, hero_sy;   /* screen cell of the hero inside the playfield */
    int cell;               /* pixels per map cell (8, or more when upscaled) */
    int frame;
    int vx, vy, vw, vh;     /* zoom crop; drawing stays inside it */
    const char *key_name;
} PuzzleView;

void puzzle_side_init(PuzzleSide *s, const char *ini_path);
int  puzzle_side_load(PuzzleSide *s);
int  puzzle_side_save(const PuzzleSide *s);

int         puzzle_shrine_count(void);
int         puzzle_shrine_cave(int id);
const char *puzzle_shrine_map(int id);
const char *puzzle_shrine_name(int id);
int         puzzle_shrine_col(int id);
int         puzzle_shrine_row(int id);
int         puzzle_shrine_kind(int id);
int         puzzle_shrine_reward(int id, PuzzleReward *out);
int         puzzle_shrines_in_cave(int cave);

int  puzzle_dist(int a, int b, int mod);
int  puzzle_delta(int from, int to, int mod);
int  puzzle_near(const char *map, int col, int row, int map_w, int radius);

void puzzle_open(PuzzleSession *s, int id, const PuzzleSide *side);
int  puzzle_input(PuzzleSession *s, int in, PuzzleSide *side, PuzzleWallet *wallet);
int  puzzle_finish_board(PuzzleSession *s, PuzzleSide *side, PuzzleWallet *wallet);
void puzzle_tick(PuzzleSession *s);

void     puzzle_lights_press(uint32_t *bits, int n, int x, int y);
int      puzzle_lights_clear(uint32_t bits, int n);
int      puzzle_lights_solve(uint32_t bits, int n, uint32_t *presses);

uint8_t  puzzle_pipe_mask(uint8_t base, int rot);
int      puzzle_pipes_linked(const uint8_t *base, const uint8_t *rot,
                             const uint8_t *role, int n);

int      puzzle_slide_push(uint8_t *tile, int dir);
int      puzzle_slide_clear(const uint8_t *tile);

void     puzzle_dial_turn(uint8_t *dial, int n, int i);
int      puzzle_dials_clear(const uint8_t *dial, int n);

const uint8_t *puzzle_paint(const uint8_t *rgb, int w, int h, const PuzzleView *v);

const char *puzzle_kind_name(int kind);
const char *puzzle_relic_name(int relic);

#endif
