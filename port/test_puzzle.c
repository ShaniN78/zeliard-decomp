/* test_puzzle.c — shrine solvers, rewards, the side file, and the overlay.
 * Prints "puzzle: N passed" so tools/check_counts.sh keeps counting the
 * original eighteen binaries. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "puzzle.h"
#include "player.h"
#include "config.h"
#include "dash.h"

static int passed, failed;

static void ck(int ok, const char *msg)
{
    if (ok) { passed++; return; }
    failed++;
    fprintf(stderr, "FAIL %s\n", msg);
}

static int shrine_guard(int id)
{
    PuzzleReward r;
    return puzzle_shrine_reward(id, &r) && r.guardian;
}

static void fill(uint8_t *rgb, int w, int h, int r, int g, int b)
{
    for (int i = 0; i < w * h; i++) {
        rgb[i * 3] = (uint8_t)r;
        rgb[i * 3 + 1] = (uint8_t)g;
        rgb[i * 3 + 2] = (uint8_t)b;
    }
}

static int px_is(const uint8_t *rgb, int w, int x, int y, int r, int g, int b)
{
    const uint8_t *p = rgb + ((size_t)y * w + x) * 3;
    return p[0] == r && p[1] == g && p[2] == b;
}

static PuzzleView view_of(const PuzzleSession *s, const PuzzleSide *side, const char *map,
                          int col, int row, int sx, int sy)
{
    PuzzleView v;
    memset(&v, 0, sizeof v);
    v.enabled = 1;
    v.session = s;
    v.side = side;
    v.map = map;
    v.map_w = 240;
    v.hero_col = col;
    v.hero_row = row;
    v.hero_sx = sx;
    v.hero_sy = sy;
    v.cell = 8;
    v.frame = 0;
    v.vx = 48;
    v.vy = 14;
    v.vw = 224;
    v.vh = 182;
    v.key_name = "E";
    return v;
}

static void test_catalog(void)
{
    ck(puzzle_shrine_count() >= 16, "at least sixteen shrines");
    int kinds[6] = {0};
    int guardians = 0;
    for (int c = 1; c <= 8; c++)
        ck(puzzle_shrines_in_cave(c) >= 2, "each cave has two shrines");
    for (int i = 0; i < puzzle_shrine_count(); i++) {
        PuzzleReward r;
        ck(puzzle_shrine_cave(i) >= 1 && puzzle_shrine_cave(i) <= 8, "cave index");
        ck(puzzle_shrine_map(i)[0] == 'M', "map name");
        ck(puzzle_shrine_kind(i) >= PZ_LIGHTS && puzzle_shrine_kind(i) <= PZ_DIALS, "kind");
        ck(puzzle_shrine_reward(i, &r) == 1, "reward");
        kinds[puzzle_shrine_kind(i)]++;
        if (r.guardian) guardians++;
        ck(r.potion == -1 || r.potion == 0 || r.potion == 1 || r.potion == 3 || r.potion == 6,
           "potion is not the feather");
        ck(r.potion != 7, "feather is never a shrine reward");
    }
    ck(kinds[PZ_LIGHTS] >= 1 && kinds[PZ_PIPES] >= 1 && kinds[PZ_SEQUENCE] >= 1, "three mechanics");
    ck(kinds[PZ_SLIDE] >= 1 && kinds[PZ_DIALS] >= 1, "slide and dials");
    ck(guardians >= 2, "at least two guardian seals");
    ck(puzzle_near("NOPE", 0, 0, 100, 8) < 0, "unknown map has no shrine");
    ck(puzzle_near("MP10", 66, 7, 240, PUZZLE_NEAR) == 0, "shelf shrine is underfoot");
    ck(puzzle_near("MP10", 1, 1, 240, PUZZLE_MARK) < 0, "a far cell shows nothing");
    ck(puzzle_dist(0, 315, 320) == 5, "column distance wraps");
    ck(puzzle_dist(1, 63, 64) == 2, "row distance wraps");
    ck(puzzle_delta(0, 315, 320) == -5, "short delta across the seam");
}

static void test_lights(void)
{
    uint32_t bits = 0;
    puzzle_lights_press(&bits, 3, 0, 0);
    ck(bits == ((1u << 0) | (1u << 1) | (1u << 3)), "corner press toggles self and two neighbours");
    bits = 0;
    puzzle_lights_press(&bits, 3, 1, 1);
    ck(bits == ((1u << 4) | (1u << 1) | (1u << 3) | (1u << 5) | (1u << 7)), "centre press toggles the plus");
    puzzle_lights_press(&bits, 3, 1, 1);
    ck(bits == 0, "a second press undoes the first");

    uint32_t full = (1u << 9) - 1u;
    ck(puzzle_lights_clear(full, 3), "a full 3x3 is lit");
    ck(!puzzle_lights_clear(full ^ 1u, 3), "one dark seal is not clear");

    for (int n = 3; n <= 4; n++) {
        uint32_t board = (1u << (n * n)) - 1u;
        puzzle_lights_press(&board, n, 0, 0);
        puzzle_lights_press(&board, n, n - 1, 1);
        puzzle_lights_press(&board, n, 1, n - 1);
        uint32_t sol = 0;
        ck(puzzle_lights_solve(board, n, &sol), n == 3 ? "3x3 solve" : "4x4 solve");
        for (int i = 0; i < n * n; i++)
            if (sol & (1u << i)) puzzle_lights_press(&board, n, i % n, i / n);
        ck(puzzle_lights_clear(board, n), n == 3 ? "3x3 solution lights every seal" : "4x4 solution lights every seal");
    }

    PuzzleSession s;
    PuzzleSide side;
    memset(&side, 0, sizeof side);
    puzzle_open(&s, 0, &side);
    ck(s.open && s.kind == PZ_LIGHTS && !puzzle_lights_clear(s.bits, s.grid), "shelf seal starts dark");
    uint32_t start = s.bits0;
    puzzle_lights_press(&s.bits, s.grid, 0, 0);
    ck(s.bits != start, "a press changes the shelf");
    puzzle_input(&s, PZ_RESET, &side, NULL);
    ck(s.bits == start && s.open, "reset restores the shelf");
    uint32_t sol = 0;
    ck(puzzle_lights_solve(s.bits, s.grid, &sol), "shelf seal is solvable");
    for (int i = 0; i < s.grid * s.grid; i++)
        if (sol & (1u << i)) puzzle_lights_press(&s.bits, s.grid, i % s.grid, i / s.grid);
    PuzzleWallet w;
    memset(&w, 0, sizeof w);
    w.gold = 10;
    w.hp = 4;
    w.max_hp = 40;
    int rc = puzzle_finish_board(&s, &side, &w);
    ck(rc == PZ_CLAIMED && (side.solved & 1u) && w.gold == 260, "solving pays the shelf gold once");
    ck(w.potions[0] == 1, "the shelf potion lands in an empty slot");
    uint32_t gold = w.gold;
    ck(puzzle_finish_board(&s, &side, &w) == PZ_STAY && w.gold == gold, "a second finish does not pay again");
    puzzle_open(&s, 0, &side);
    ck(s.phase == PZ_PHASE_DONE, "a claimed seal opens as already open");
    memset(&w.potions, 2, 5);
    /* shrine 2 pays a potion; a full bag becomes gold instead */
    PuzzleSide side2;
    memset(&side2, 0, sizeof side2);
    puzzle_open(&s, 2, &side2);
    uint8_t zrot[16];
    memset(zrot, 0, sizeof zrot);
    ck(!puzzle_pipes_linked(s.base, s.rot, s.role, s.grid), "the alcove circuit starts broken");
    ck(puzzle_pipes_linked(s.base, zrot, s.role, s.grid), "the alcove circuit links when every stone is home");
    memcpy(s.rot, zrot, sizeof s.rot);
    memset(&w, 0, sizeof w);
    w.gold = 5;
    memset(w.potions, 2, 5);
    rc = puzzle_finish_board(&s, &side2, &w);
    ck(rc == PZ_CLAIMED && w.gold == 5 + 400 + PUZZLE_BAG_GOLD, "a full bag pays gold instead of a potion");
    ck(w.potions[0] == 2, "a full bag is not overwritten");
}

static void test_pipes_unit(void)
{
    ck(puzzle_pipe_mask(5, 0) == 5, "a north-south pipe at rest");
    ck(puzzle_pipe_mask(5, 1) == 10, "one turn makes it east-west");
    ck(puzzle_pipe_mask(5, 2) == 5, "two turns restore it");
    uint8_t base[9] = {2, 10, 0, 0, 0, 0, 0, 0, 0};
    uint8_t rot[9] = {0};
    uint8_t role[9] = {1, 2, 0, 0, 0, 0, 0, 0, 0};
    ck(puzzle_pipes_linked(base, rot, role, 3), "source east into a target");
    rot[0] = 1;
    ck(!puzzle_pipes_linked(base, rot, role, 3), "a turned source misses the target");
}

static void test_sequence(void)
{
    PuzzleSession s;
    PuzzleSide side;
    PuzzleWallet w;
    memset(&side, 0, sizeof side);
    memset(&w, 0, sizeof w);
    w.hp = 3;
    w.max_hp = 40;
    w.almas = 1;
    puzzle_open(&s, 1, &side);
    ck(s.phase == PZ_PHASE_WATCH && s.seq_len == 4, "the east shelf shows a pattern");
    int guard = 0;
    while (s.phase == PZ_PHASE_WATCH && guard++ < 400) puzzle_tick(&s);
    ck(s.phase == PZ_PHASE_PLAY, "the pattern ends and the shrine listens");
    s.cx = s.seq[0] == 0 ? 1 : 0;
    puzzle_input(&s, PZ_CONFIRM, &side, &w);
    ck(s.phase == PZ_PHASE_WATCH && s.seq_pos == 0, "a wrong rune plays the pattern again");
    puzzle_input(&s, PZ_CONFIRM, &side, &w);
    ck(s.phase == PZ_PHASE_PLAY, "enter skips a replay");
    for (int i = 0; i < s.seq_len; i++) {
        s.cx = s.seq[i];
        puzzle_input(&s, PZ_CONFIRM, &side, &w);
    }
    ck(s.phase == PZ_PHASE_BANNER && w.hp == 40 && w.almas == 6, "the right pattern heals and pays almas");
    ck(side.solved & (1u << 1), "the east shelf is claimed");
    puzzle_input(&s, PZ_CANCEL, &side, &w);
    ck(!s.open && w.almas == 6, "esc leaves the reward in place");
}

static void test_slide_and_dials(void)
{
    uint8_t tile[9] = {1, 2, 3, 4, 5, 6, 7, 8, 0};
    ck(puzzle_slide_clear(tile), "identity is the open seal");
    ck(!puzzle_slide_push(tile, 2), "the gap cannot move down off the board");
    ck(puzzle_slide_push(tile, 3), "the gap moves left");
    ck(tile[7] == 0 && tile[8] == 8, "the block slides into the gap");
    ck(puzzle_slide_push(tile, 1), "the gap moves back");
    ck(puzzle_slide_clear(tile), "the seal is shut again");

    PuzzleSession s;
    PuzzleSide side;
    PuzzleWallet w;
    memset(&side, 0, sizeof side);
    memset(&w, 0, sizeof w);
    puzzle_open(&s, 5, &side);
    ck(s.kind == PZ_SLIDE && !puzzle_slide_clear(s.tile), "the row shelf starts scrambled");
    uint8_t saved[9];
    memcpy(saved, s.tile, 9);
    puzzle_slide_push(s.tile, 0);
    puzzle_input(&s, PZ_RESET, &side, &w);
    ck(memcmp(s.tile, saved, 9) == 0, "reset puts the blocks back");
    for (int i = 0; i < 8; i++) s.tile[i] = (uint8_t)(i + 1);
    s.tile[8] = 0;
    w.almas = 2;
    ck(puzzle_finish_board(&s, &side, &w) == PZ_CLAIMED && w.almas == 17, "the shelf pays its almas");
    ck(w.potions[0] == 4, "the spell-refill potion is drug id 3");

    uint8_t dial[4] = {0, 0, 0, 0};
    puzzle_dial_turn(dial, 3, 0);
    ck(dial[0] == 1 && dial[1] == 1 && dial[2] == 0, "turning a dial turns its neighbour");
    puzzle_dial_turn(dial, 3, 0);
    puzzle_dial_turn(dial, 3, 0);
    puzzle_dial_turn(dial, 3, 0);
    ck(puzzle_dials_clear(dial, 3), "four turns undo one");

    memset(&side, 0, sizeof side);
    memset(&w, 0, sizeof w);
    w.magic_max[0] = 5;
    w.magic_count[0] = 1;
    w.magic_max[3] = 2;
    puzzle_open(&s, 3, &side);
    ck(s.kind == PZ_DIALS && !puzzle_dials_clear(s.dial, s.dial_n), "the key alcove dials start off");
    memcpy(s.dial0, s.dial, 4);
    memset(s.dial, 0, 4);
    ck(puzzle_finish_board(&s, &side, &w) == PZ_CLAIMED, "matched dials open the alcove");
    ck(w.magic_count[0] == 5 && w.magic_count[3] == 2 && w.almas == 10, "the alcove refills magic and pays almas");
    puzzle_open(&s, 3, &side);
    ck(s.phase == PZ_PHASE_DONE, "claimed dials do not reset the reward");
}

static void test_guardian(void)
{
    PuzzleSession s;
    PuzzleSide side;
    PuzzleWallet w;
    memset(&side, 0, sizeof side);
    memset(&w, 0, sizeof w);
    w.hp = 9;
    w.max_hp = 30;
    puzzle_open(&s, 7, &side);
    ck(s.kind == PZ_SEQUENCE && shrine_guard(s.id), "Helada is a guardian seal");
    puzzle_input(&s, PZ_CONFIRM, &side, &w);
    ck(s.phase == PZ_PHASE_PLAY, "enter starts the answer");
    for (int i = 0; i < s.seq_len; i++) {
        s.cx = s.seq[i];
        puzzle_input(&s, PZ_CONFIRM, &side, &w);
    }
    ck(s.phase == PZ_PHASE_GUARD && s.p_hp == 10 && s.g_hp == 20, "the guardian wakes with both bars full");
    ck(!(side.solved & (1u << 7)), "waking is not yet a claim");
    for (int i = 0; i < 6; i++) {
        s.cx = PZ_STRIKE;
        puzzle_input(&s, PZ_CONFIRM, &side, &w);
    }
    ck(s.phase == PZ_PHASE_GUARD && !(side.solved & (1u << 7)), "mashing strike does not win");
    ck(s.p_hp == s.p_max, "a fall puts the hero back on their feet");
    ck(strstr(s.note, "stagger") != NULL, "the seal tells you it held");
    puzzle_input(&s, PZ_RESET, &side, &w);
    ck(s.phase == PZ_PHASE_GUARD && s.g_hp == s.g_max && s.g_turn == 0, "reset restarts the fight");
    int steps = 0;
    while (s.phase == PZ_PHASE_GUARD && steps < 16) {
        s.cx = (steps % 3 == 0) ? PZ_STRIKE : (steps % 3 == 1) ? PZ_FOCUS : PZ_GUARD;
        puzzle_input(&s, PZ_CONFIRM, &side, &w);
        steps++;
    }
    ck(s.phase == PZ_PHASE_BANNER && (side.solved & (1u << 7)), "strike, focus, guard fells the guardian");
    ck(w.max_hp == 40 && w.hp == 40 && w.gold == 1000, "the relic raises max life and pays");
    ck(side.relics & (1u << 1), "the ember seal is recorded");
    ck(strcmp(puzzle_relic_name(1), "Seal of Embers") == 0, "relic name");
    puzzle_input(&s, PZ_CANCEL, &side, &w);
    ck(!s.open, "esc closes the banner");
}

static void test_cancel_and_mp(void)
{
    PuzzleSession s;
    PuzzleSide side;
    PuzzleWallet w;
    memset(&side, 0, sizeof side);
    memset(&w, 0, sizeof w);
    w.gold = 7;
    puzzle_open(&s, 4, &side);
    uint32_t bits = s.bits;
    puzzle_input(&s, PZ_CANCEL, &side, &w);
    ck(!s.open && side.solved == 0 && w.gold == 7, "esc cancels without a reward");
    puzzle_open(&s, 4, &side);
    ck(s.bits == bits, "reopening restores the same scramble");
    memset(&w, 0, sizeof w);
    w.magic_max[1] = 4;
    w.magic_count[1] = 0;
    uint32_t sol = 0;
    ck(puzzle_lights_solve(s.bits, s.grid, &sol), "gallery seal solves");
    for (int i = 0; i < s.grid * s.grid; i++)
        if (sol & (1u << i)) puzzle_lights_press(&s.bits, s.grid, i % s.grid, i / s.grid);
    ck(puzzle_finish_board(&s, &side, &w) == PZ_CLAIMED && w.gold == 600, "gallery pays 600");
    ck(w.magic_count[1] == 0, "a gold seal does not refill magic");

    memset(&side, 0, sizeof side);
    memset(&w, 0, sizeof w);
    w.magic_max[2] = 9;
    w.magic_count[2] = 1;
    puzzle_open(&s, 9, &side);
    sol = 0;
    ck(puzzle_lights_solve(s.bits, s.grid, &sol), "tumba east solves");
    for (int i = 0; i < s.grid * s.grid; i++)
        if (sol & (1u << i)) puzzle_lights_press(&s.bits, s.grid, i % s.grid, i / s.grid);
    ck(puzzle_finish_board(&s, &side, &w) == PZ_CLAIMED, "tumba east claims");
    ck(w.magic_count[2] == 9 && w.gold == 1200, "tumba east refills the spell and pays");
}

static void test_side_and_usr(void)
{
    char dir[] = "/tmp/puztestXXXXXX";
    ck(mkdtemp(dir) != NULL, "temp dir");
    char ini[256], usr[256];
    snprintf(ini, sizeof ini, "%s/zeliard.ini", dir);
    snprintf(usr, sizeof usr, "%s/HERO.usr", dir);

    static Game g;
    memset(&g, 0, sizeof g);
    memset(g.page, 0x5A, sizeof g.page);
    ck(player_save_usr(&g, dir, "HERO") == 0, "usr save writes");
    uint8_t before[256], after[256];
    FILE *f = fopen(usr, "rb");
    ck(f && fread(before, 1, 256, f) == 256, "usr is 256 bytes");
    if (f) fclose(f);

    PuzzleSide s;
    puzzle_side_init(&s, ini);
    ck(strstr(s.path, "zeliard-puzzles.dat") != NULL, "side file is zeliard-puzzles.dat");
    ck(strstr(s.path, "zeliard-rpg.dat") == NULL, "side file is not the rpg file");
    ck(strstr(s.path, "zeliard-bounties.dat") == NULL, "side file is not the bounty file");
    ck(strstr(s.path, ".usr") == NULL, "side file is not a usr");
    s.solved = (1u << 2) | (1u << 7);
    s.relics = 1u << 1;
    s.dirty = 1;
    ck(puzzle_side_save(&s) == 0, "side file saves");

    f = fopen(usr, "rb");
    ck(f && fread(after, 1, 256, f) == 256, "usr still 256 bytes");
    if (f) fclose(f);
    ck(memcmp(before, after, 256) == 0, "the usr bytes are unchanged");

    PuzzleSide t;
    puzzle_side_init(&t, ini);
    ck(puzzle_side_load(&t) == 0, "side file loads");
    ck(t.solved == s.solved && t.relics == s.relics, "solved seals and the relic round-trip");

    FILE *bad = fopen(s.path, "w");
    if (bad) { fputs("NOPE\n", bad); fclose(bad); }
    PuzzleSide u;
    puzzle_side_init(&u, ini);
    u.solved = 0x3;
    ck(puzzle_side_load(&u) == 0 && u.solved == 0x3, "a foreign file is left alone");

    remove(s.path);
    remove(usr);
    rmdir(dir);
}

static void test_config(void)
{
    Config c;
    config_init(&c);
    ck(c.cave_puzzles == -1, "cave_puzzles starts unset");
    ck(config_parse(&c, "cave_puzzles=on\nkey.interact=E\npad.interact=Right Stick\n") == 3,
       "the toggle and both bindings parse");
    ck(c.cave_puzzles == 1, "on sticks");
    ck(c.n_key == 1 && strcmp(c.key[0].action, "interact") == 0 && strcmp(c.key[0].value, "E") == 0,
       "key.interact is kept");
    ck(c.n_pad == 1 && strcmp(c.pad[0].action, "interact") == 0, "pad.interact is kept");
    char out[512];
    config_render(&c, out, sizeof out);
    ck(strstr(out, "cave_puzzles=on\n") != NULL, "cave_puzzles=on is written");
    ck(strstr(out, "key.interact=E\n") != NULL, "key.interact is written");
    config_init(&c);
    ck(config_set(&c, "cave_puzzles", "maybe") == 0 && c.cave_puzzles == -1, "a bad value stays unset");
    ck(config_set(&c, "cave_puzzles", "off") == 1 && c.cave_puzzles == 0, "off sticks");
    config_render(&c, out, sizeof out);
    ck(strstr(out, "cave_puzzles=off\n") != NULL, "off is written");
}

static void test_paint(void)
{
    enum { W = 320, H = 200 };
    static uint8_t rgb[W * H * 3];
    fill(rgb, W, H, 9, 8, 7);
    PuzzleSession s;
    PuzzleSide side;
    memset(&s, 0, sizeof s);
    memset(&side, 0, sizeof side);
    PuzzleView v = view_of(&s, &side, "MP10", 1, 1, 4, 4);
    v.enabled = 0;
    const uint8_t *p = puzzle_paint(rgb, W, H, &v);
    ck(p == rgb, "a disabled view is the same buffer");

    v.enabled = 1;
    p = puzzle_paint(rgb, W, H, &v);
    ck(p == rgb, "nothing nearby leaves the picture alone");

    v.hero_col = 66;
    v.hero_row = 7;
    v.hero_sx = 4;
    v.hero_sy = 4;
    p = puzzle_paint(rgb, W, H, &v);
    ck(p != rgb, "a shrine underfoot draws");
    ck(px_is(p, W, 47, 20, 9, 8, 7), "the stone frame outside the crop is untouched");
    ck(px_is(p, W, 55, 18, 9, 8, 7), "the examine prompt is not on the playfield");
    ck(!px_is(p, W, 84, 50, 9, 8, 7), "the rune sits on the hero's cell");
    {
        DashFlags f;
        DashPaint paint;
        DashLayout L;
        int ow = 0, oh = 0;
        memset(&f, 0, sizeof f);
        memset(&paint, 0, sizeof paint);
        f.scene = DASH_SCENE_OTHER;
        f.puzzle = f.hud_exp = f.stamina = f.elemental = f.bounty = 1;
        ck(dash_compose(rgb, W, H, &f, &paint, &ow, &oh) == rgb, "intro hides the examine prompt");
        f.scene = DASH_SCENE_CAVE;
        paint.prompt = "[E] Examine";
        const uint8_t *band = dash_compose(rgb, W, H, &f, &paint, &ow, &oh);
        dash_layout(W, H, &f, &L);
        ck(band != rgb && oh == H + DASH_EXTRA && dash_layout_clear(&L),
           "examine sits in the dashboard with the other readouts");
        ck(band[(18 * W + 55) * 3] == 9 && band[(18 * W + 55) * 3 + 1] == 8,
           "compose does not cover the old prompt pixel");
    }

    puzzle_open(&s, 0, &side);
    v.session = &s;
    p = puzzle_paint(rgb, W, H, &v);
    ck(p != rgb, "an open seal draws an overlay");
    ck(px_is(p, W, 0, 0, 9, 8, 7), "the overlay does not paint the corner");
    ck(px_is(p, W, 47, 30, 9, 8, 7), "the overlay stops at the crop edge");
    ck(px_is(p, W, 48, 14, 212, 170, 64), "the overlay border is the gold frame");
    ck(px_is(p, W, 70, 40, 12, 14, 28), "the overlay panel fills the crop");
    ck(px_is(rgb, W, 70, 40, 9, 8, 7), "the caller's buffer is not rewritten");
}

int main(void)
{
    test_catalog();
    test_lights();
    test_pipes_unit();
    test_sequence();
    test_slide_and_dials();
    test_guardian();
    test_cancel_and_mp();
    test_side_and_usr();
    test_config();
    test_paint();
    if (failed) {
        fprintf(stderr, "puzzle: %d passed, %d failed\n", passed, failed);
        return 1;
    }
    printf("puzzle: %d passed\n", passed);
    return 0;
}
