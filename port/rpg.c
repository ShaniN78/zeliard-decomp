/* rpg.c — sage EXP readout, the character page, and the kill bestiary.
 * See rpg.h.  Presentation and a side file only. */
#include "rpg.h"
#include "physics.h"
#include "player.h"
#include "enemy.h"
#include "shop.h"
#include "status.h"
#include "extra.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- queries */

unsigned rpg_exp_need(const Game *g)
{
    unsigned lv = g ? g->level : 0;
    if (lv > 15) lv = 15;
    return EXP_NEXT[lv];
}

int rpg_shown_level(const Game *g)
{
    return g ? (int)g->level + 1 : 1;
}

const char *rpg_next_sage(const Game *g)
{
    static const char *const name[8] = {
        "Marid", "Yasmin", "Hajjar", "Chiriga", "Hisham", "Maryam", "Saied", "Indihar"
    };
    unsigned lv = g ? g->level : 0;
    for (int i = 0; i < 8; i++)
        if (lv < SAGE_MAX_LEVEL[i]) return name[i];
    return NULL;
}

int rpg_sage_ready(const Game *g)
{
    if (!g || !rpg_next_sage(g)) return 0;
    return g->exp >= rpg_exp_need(g);
}

unsigned rpg_attack(const Game *g)
{
    if (!g) return 0;
    return damage_for_source(g, 1);
}

int rpg_touch_divisor(const Game *g)
{
    /* 75E2: dmg = (dmg/2) >> ((shield+1)/2), i.e. /4, /4, /8, /8, /16, /16.
     * Shield 7 (Mirror) is the next step, /32, the same shift the fight uses. */
    if (!g || !g->shield) return 1;
    int sh = g->shield;
    if (sh > 6 && !extra_shield_name(sh, 0)) sh = 6;
    return 2 << ((sh + 1) / 2);
}

void rpg_play_time(const RpgSide *s, char *buf, int n)
{
    uint64_t ms = s ? s->msec_x10 / 10 : 0;
    uint64_t sec = ms / 1000;
    unsigned hh = (unsigned)(sec / 3600);
    unsigned mm = (unsigned)((sec / 60) % 60);
    unsigned ss = (unsigned)(sec % 60);
    if (hh > 999) hh = 999;
    snprintf(buf, n > 0 ? (size_t)n : 0, "%02u:%02u:%02u", hh, mm, ss);
}

/* ---------------------------------------------------------------- bestiary */

static RpgSide *bound;

void rpg_bind(RpgSide *s) { bound = s; }

void rpg_note_kill(int cavern, int cls)
{
    if (!bound || !bound->track) return;
    if (cavern < 1 || cavern > RPG_CAVERNS || cls < 0 || cls >= RPG_CLASSES) return;
    bound->kills[cavern - 1][cls]++;
    bound->dirty = 1;
}

void rpg_tick(RpgSide *s, int speed)
{
    if (!s || !s->track) return;
    if (speed < 1) speed = 5;
    if (speed > 10) speed = 10;
    s->frames++;
    s->msec_x10 += (uint64_t)speed * 169u;      /* SPEED_FRAME_MS = 16.9 * FF33 */
    s->dirty = 1;
    if ((s->frames & 255u) == 0) rpg_side_save(s);
}

void rpg_features_tick(RpgSide *s, const Game *g, int speed, int page_on)
{
    if (!s) return;
    if (page_on && s->track) rpg_tick(s, speed);
    if (!g || (!s->skills.active && !s->charms.active)) return;
    if (s->skills.active) {
        uint16_t before = s->skills.banked;
        skills_sync_level(&s->skills, g->level);
        skills_note_place(g->cur_map);
        if (s->skills.banked != before) s->dirty = 1;
    }
    if ((++s->skills.pulse & 63u) == 0 && (s->dirty || s->skills.dirty || s->charms.dirty))
        rpg_side_save(s);
}

/* docs/ENEMIES.md class names.  A NULL class is the lower half of a tall
 * sprite or an unused slot; it is shown only if a kill was actually counted. */
static const char *const BEAST[RPG_CAVERNS][RPG_CLASSES] = {
    { "Bat", "Snail", "Frog", "Hedgehog", NULL, NULL, NULL, NULL },
    { "Plant", NULL, "Blue slime", "Red hopper", "Green bird", "Red bird", NULL, NULL },
    { "Spider", "Red hopper", "Snake", "Beetle", NULL, NULL, NULL, NULL },
    { "Shell", "Green slime", "Icicle", "Icicle", "Blade", NULL, NULL, NULL },
    { "Spitter", NULL, "Slime", "Charger", "Floater", NULL, NULL, NULL },
    { "Ghost", NULL, "Fish", "Beast", "Rock", NULL, NULL, NULL },
    { "Walker", NULL, "Tall spitter", NULL, "Hedgehog", NULL, NULL, NULL },
    { "Charger", NULL, "Walker", "Gunner", "Flier", NULL, NULL, NULL },
};

static const char *beast_name(int cav, int cls)
{
    const char *n = BEAST[cav][cls];
    return n ? n : "Foe";
}

/* -------------------------------------------------------------- side file */

void rpg_side_init(RpgSide *s, const char *ini_path)
{
    int track = s->track;
    memset(s, 0, sizeof *s);
    s->track = track;
    if (!ini_path || !ini_path[0]) {
        snprintf(s->path, sizeof s->path, "zeliard-rpg.dat");
        return;
    }
    snprintf(s->path, sizeof s->path, "%s", ini_path);
    char *slash = strrchr(s->path, '/');
#ifdef _WIN32
    char *bslash = strrchr(s->path, '\\');
    if (bslash > slash) slash = bslash;
#endif
    if (!slash) {
        snprintf(s->path, sizeof s->path, "zeliard-rpg.dat");
        return;
    }
    size_t used = (size_t)(slash + 1 - s->path);
    snprintf(slash + 1, sizeof s->path - used, "zeliard-rpg.dat");
}

int rpg_side_load(RpgSide *s)
{
    FILE *f = fopen(s->path, "r");
    if (!f) return 0;
    char line[128];
    if (!fgets(line, sizeof line, f) || strncmp(line, "ZELRPG1", 7) != 0) {
        fclose(f);
        return 0;                               /* not our file: leave the record alone */
    }
    while (fgets(line, sizeof line, f)) {
        unsigned a, b, c;
        unsigned long long t;
        if (sscanf(line, "frames %u", &a) == 1) s->frames = a;
        else if (sscanf(line, "msec_x10 %llu", &t) == 1) s->msec_x10 = (uint64_t)t;
        else if (sscanf(line, "k %u %u %u", &a, &b, &c) == 3 &&
                 a >= 1 && a <= RPG_CAVERNS && b < RPG_CLASSES)
            s->kills[a - 1][b] = c;
        else if (sscanf(line, "build %u", &a) == 1) s->file_build = a;
        else if (skills_side_parse(&s->skills, line)) { /* consumed */ }
        else if (charms_side_parse(&s->charms, line)) { /* consumed */ }
    }
    fclose(f);
    s->dirty = 0;
    return 0;
}

int rpg_side_save(const RpgSide *s)
{
    if (!s || !s->path[0]) return -1;
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", s->path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "ZELRPG1\n");
    fprintf(f, "# zeliard rpg side file — not a NAME.USR save\n");
    fprintf(f, "frames %u\n", s->frames);
    fprintf(f, "msec_x10 %llu\n", (unsigned long long)s->msec_x10);
    for (int c = 0; c < RPG_CAVERNS; c++)
        for (int k = 0; k < RPG_CLASSES; k++)
            if (s->kills[c][k])
                fprintf(f, "k %d %d %u\n", c + 1, k, s->kills[c][k]);
    if (skills_side_used(&s->skills) || charms_side_used(&s->charms)) {
        fprintf(f, "build 2\n");
        skills_side_write(f, &s->skills);
        charms_side_write(f, &s->charms);
    }
    if (fclose(f)) { remove(tmp); return -1; }
    if (rename(tmp, s->path)) { remove(tmp); return -1; }
    return 0;
}

/* --------------------------------------------------------------- overlay */

/* 5x7 glyphs, bit 4 is the left pixel.  Missing characters draw as a box. */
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
    static const uint8_t LOWER[26][7] = {
        {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E},
        {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F},
        {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, {0x06,0x08,0x08,0x1E,0x08,0x08,0x08},
        {0x00,0x00,0x0F,0x11,0x0F,0x01,0x0E}, {0x10,0x10,0x16,0x19,0x11,0x11,0x11},
        {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, {0x02,0x00,0x06,0x02,0x02,0x12,0x0C},
        {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},
        {0x00,0x00,0x1A,0x15,0x15,0x11,0x11}, {0x00,0x00,0x16,0x19,0x11,0x11,0x11},
        {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10},
        {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01}, {0x00,0x00,0x16,0x19,0x10,0x10,0x10},
        {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, {0x08,0x08,0x1E,0x08,0x08,0x09,0x06},
        {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, {0x00,0x00,0x11,0x11,0x11,0x0A,0x04},
        {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11},
        {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F},
    };
    static const uint8_t SLASH[7]  = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
    static const uint8_t COLON[7]  = {0x00,0x04,0x04,0x00,0x04,0x04,0x00};
    static const uint8_t PLUS[7]   = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const uint8_t MINUS[7]  = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t DOT[7]    = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const uint8_t COMMA[7]  = {0x00,0x00,0x00,0x00,0x06,0x04,0x08};
    static const uint8_t APOS[7]   = {0x06,0x04,0x08,0x00,0x00,0x00,0x00};
    static const uint8_t LP[7]     = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t RP[7]     = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
    static const uint8_t BOX[7]    = {0x1F,0x11,0x11,0x11,0x11,0x11,0x1F};
    if (ch >= '0' && ch <= '9') return DIGIT[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return UPPER[ch - 'A'];
    if (ch >= 'a' && ch <= 'z') return LOWER[ch - 'a'];
    switch (ch) {
    case '/': return SLASH; case ':': return COLON; case '+': return PLUS;
    case '-': return MINUS; case '.': return DOT;   case ',': return COMMA;
    case '\'': return APOS; case '(': return LP;    case ')': return RP;
    default: return BOX;
    }
}

static void blend(uint8_t *p, int r, int g, int b, int a)
{
    if (a >= 255) { p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b; return; }
    if (a <= 0) return;
    p[0] = (uint8_t)((p[0] * (255 - a) + r * a) / 255);
    p[1] = (uint8_t)((p[1] * (255 - a) + g * a) / 255);
    p[2] = (uint8_t)((p[2] * (255 - a) + b * a) / 255);
}

static void fill_rect(uint8_t *px, int w, int h, int x, int y, int rw, int rh,
                      int r, int g, int b, int a)
{
    if (rw <= 0 || rh <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + rw, y1 = y + rh;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++)
            blend(px + ((size_t)yy * w + xx) * 3, r, g, b, a);
}

static void stroke_rect(uint8_t *px, int w, int h, int x, int y, int rw, int rh,
                        int t, int r, int g, int b)
{
    fill_rect(px, w, h, x, y, rw, t, r, g, b, 255);
    fill_rect(px, w, h, x, y + rh - t, rw, t, r, g, b, 255);
    fill_rect(px, w, h, x, y, t, rh, r, g, b, 255);
    fill_rect(px, w, h, x + rw - t, y, t, rh, r, g, b, 255);
}

/* Draw `s` in source pixels, then scale each glyph pixel to a solid block.
 * Returns the advance in source pixels. */
static int draw_text(uint8_t *px, int w, int h, int scale, int sx, int sy,
                     const char *s, int r, int g, int b)
{
    if (scale < 1) scale = 1;
    int x = sx;
    for (; s && *s; s++) {
        if (*s == ' ') { x += 4; continue; }
        const uint8_t *rows = glyph_rows((unsigned char)*s);
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if ((rows[row] >> (4 - col)) & 1)
                    fill_rect(px, w, h, (x + col) * scale, (sy + row) * scale,
                              scale, scale, r, g, b, 255);
        x += 6;
    }
    return x - sx;
}

static int text_width(const char *s)
{
    int n = 0;
    for (; s && *s; s++) n += (*s == ' ') ? 4 : 6;
    return n;
}

static void join_name(char *out, size_t n, const char *a, const char *b)
{
    while (b && *b == ' ') b++;
    if (b && *b) snprintf(out, n, "%s %s", a, b);
    else snprintf(out, n, "%s", a ? a : "");
    for (char *p = out; *p; p++) if (*p == '\\') *p = '\'';
}

static void sword_base_text(const Game *g, char *out, size_t n)
{
    static const int base[6] = {1, 2, 4, 8, 32, 127};
    int b;
    if (g->sword > 6 && extra_sword_base(g->sword) > 0) b = extra_sword_base(g->sword);
    else {
        int sw = g->sword ? g->sword : 1;
        if (sw > 6) sw = 6;
        b = base[sw - 1];
    }
    snprintf(out, n, "%d + Lv/2, x%d", b, (int)g->attack_bonus + 1);
}

void rpg_gear_text(const Game *g, char *sword, char *shield, char *magic, int n)
{
    if (!sword || !shield || !magic || n <= 0) return;
    size_t nb = (size_t)n;
    sword[0] = shield[0] = magic[0] = 0;
    if (!g) return;
    if (g->sword >= 1 && g->sword <= 6)
        join_name(sword, nb, SWORD_NAME[g->sword - 1][0], SWORD_NAME[g->sword - 1][1]);
    else if (g->sword > 6 && extra_sword_name(g->sword, 0))
        join_name(sword, nb, extra_sword_name(g->sword, 0), extra_sword_name(g->sword, 1));
    if (g->shield >= 1 && g->shield <= 6)
        join_name(shield, nb, SHIELD_NAME[g->shield - 1][0], SHIELD_NAME[g->shield - 1][1]);
    else if (g->shield > 6 && extra_shield_name(g->shield, 0))
        join_name(shield, nb, extra_shield_name(g->shield, 0), extra_shield_name(g->shield, 1));
    if (g->magic_sel >= 1 && g->magic_sel <= 7)
        snprintf(magic, nb, "%s  %u/%u", MAGIC_NAME[g->magic_sel - 1],
                 g->magic_count[g->magic_sel - 1], g->magic_max[g->magic_sel - 1]);
    else if (g->magic_sel > 7 && extra_spell_name(g->magic_sel))
        snprintf(magic, nb, "%s  %d/%d", extra_spell_name(g->magic_sel),
                 extra_charges_of(g->magic_sel), extra_max_of(g->magic_sel));
}

static unsigned shield_max(const Game *g)
{
    return (unsigned)g->page[P_SHIELD_MAX] | ((unsigned)g->page[P_SHIELD_MAX + 1] << 8);
}

static void draw_hud(uint8_t *px, int w, int h, int scale, const Game *g)
{
    char line[48];
    unsigned need = rpg_exp_need(g);
    int ready = rpg_sage_ready(g);
    snprintf(line, sizeof line, "Lv %d  EXP %u/%u%s",
             rpg_shown_level(g), g ? g->exp : 0, need, ready ? " ready" : "");
    int tw = text_width(line);
    int bw = w / scale, bh = h / scale;
    /* zoom=1 crops the stone border (present.h: x 48, y 14, 224x182 of a
     * 320x200 picture). A chip at y=2 never reaches the window. Sit it in
     * the playfield, which that crop keeps. */
    int x = 50, y = 16;
    if (bw >= 96 && x + tw + 6 > bw - 48) x = bw - 48 - (tw + 6);
    if (x < 48) x = 2;
    if (y + 9 > bh) y = 0;
    fill_rect(px, w, h, x * scale, y * scale, (tw + 6) * scale, 9 * scale, 8, 12, 22, 210);
    stroke_rect(px, w, h, x * scale, y * scale, (tw + 6) * scale, 9 * scale, scale, 186, 154, 78);
    draw_text(px, w, h, scale, x + 3, y + 1, line,
              ready ? 140 : 236, ready ? 214 : 236, ready ? 150 : 236);
}

typedef struct Col {
    uint8_t *px; int w, h, scale;
    int x, y, y0, y1;           /* source pixels */
} Col;

static void col_line(Col *c, const char *s, int r, int g, int b)
{
    if (c->y + 8 > c->y1) return;
    draw_text(c->px, c->w, c->h, c->scale, c->x, c->y, s, r, g, b);
    c->y += 8;
}

static void draw_page(uint8_t *px, int w, int h, int scale, const Game *g, const RpgSide *side)
{
    int bw = w / scale, bh = h / scale;
    int pw = bw - 16, ph = bh - 12;
    if (pw > 300) pw = 300;
    if (ph > 186) ph = 186;
    if (pw < 80 || ph < 40) return;
    int x0 = (bw - pw) / 2, y0 = (bh - ph) / 2;
    fill_rect(px, w, h, 0, 0, w, h, 4, 6, 12, 90);
    fill_rect(px, w, h, x0 * scale, y0 * scale, pw * scale, ph * scale, 14, 18, 32, 236);
    stroke_rect(px, w, h, x0 * scale, y0 * scale, pw * scale, ph * scale, scale, 196, 164, 90);

    const int label_r = 148, label_g = 166, label_b = 188;
    const int value_r = 236, value_g = 240, value_b = 244;
    Col L = { px, w, h, scale, x0 + 6, y0 + 5, y0 + 5, y0 + ph - 4 };
    Col R = L;
    R.x = x0 + pw / 2 + 2;

    col_line(&L, "Character", 232, 206, 130);
    char buf[64], name[40];
    snprintf(buf, sizeof buf, "Level %d", rpg_shown_level(g));
    col_line(&L, buf, value_r, value_g, value_b);
    unsigned need = rpg_exp_need(g);
    snprintf(buf, sizeof buf, "EXP %u / %u", g->exp, need);
    col_line(&L, buf, rpg_sage_ready(g) ? 140 : value_r,
             rpg_sage_ready(g) ? 214 : value_g, rpg_sage_ready(g) ? 150 : value_b);
    const char *sage = rpg_next_sage(g);
    if (!sage) snprintf(buf, sizeof buf, "No further sage");
    else if (rpg_sage_ready(g)) snprintf(buf, sizeof buf, "%s can raise you", sage);
    else snprintf(buf, sizeof buf, "Next sage  %s", sage);
    col_line(&L, buf, label_r, label_g, label_b);
    snprintf(buf, sizeof buf, "HP  %u / %u", g->hp, g->max_hp);
    col_line(&L, buf, value_r, value_g, value_b);
    snprintf(buf, sizeof buf, "Gold  %u", (unsigned)g->gold);
    col_line(&L, buf, value_r, value_g, value_b);
    snprintf(buf, sizeof buf, "Almas  %u", g->almas);
    col_line(&L, buf, value_r, value_g, value_b);
    L.y += 4;

    char shield_name[40], magic_line[40];
    rpg_gear_text(g, name, shield_name, magic_line, (int)sizeof name);
    if (!name[0]) snprintf(name, sizeof name, "none");
    snprintf(buf, sizeof buf, "Sword  %s", name);
    col_line(&L, buf, value_r, value_g, value_b);
    snprintf(buf, sizeof buf, "Attack  %u", rpg_attack(g));
    col_line(&L, buf, value_r, value_g, value_b);
    sword_base_text(g, name, sizeof name);
    col_line(&L, name, label_r, label_g, label_b);

    if (!shield_name[0]) snprintf(shield_name, sizeof shield_name, "none");
    snprintf(buf, sizeof buf, "Shield  %s", shield_name);
    col_line(&L, buf, value_r, value_g, value_b);
    if (g->shield) {
        unsigned mx = shield_max(g);
        if (mx) snprintf(buf, sizeof buf, "Durability  %u/%u", g->shield_hp, mx);
        else snprintf(buf, sizeof buf, "Durability  %u", g->shield_hp);
        col_line(&L, buf, label_r, label_g, label_b);
        snprintf(buf, sizeof buf, "Touch taken  1/%d", rpg_touch_divisor(g));
    } else snprintf(buf, sizeof buf, "Touch taken  full");
    col_line(&L, buf, label_r, label_g, label_b);

    if (magic_line[0]) snprintf(buf, sizeof buf, "Magic  %s", magic_line);
    else snprintf(buf, sizeof buf, "Magic  none");
    col_line(&L, buf, value_r, value_g, value_b);
    if (g->shoes >= 1 && g->shoes <= 5)
        join_name(name, sizeof name, ITEM_NAME[g->shoes][0], ITEM_NAME[g->shoes][1]);
    else snprintf(name, sizeof name, "nothing");
    snprintf(buf, sizeof buf, "Worn  %s", name);
    col_line(&L, buf, value_r, value_g, value_b);

    char clock[16];
    rpg_play_time(side, clock, sizeof clock);
    snprintf(buf, sizeof buf, "Play  %s", clock);
    col_line(&R, buf, 232, 206, 130);
    col_line(&R, "Tab closes", label_r, label_g, label_b);
    R.y += 4;
    col_line(&R, "Bag", 232, 206, 130);
    int bag = 0;
    if (g->keys) { snprintf(buf, sizeof buf, "Key x%u", g->keys); col_line(&R, buf, value_r, value_g, value_b); bag++; }
    if (g->lion_keys) { snprintf(buf, sizeof buf, "Lion key x%u", g->lion_keys); col_line(&R, buf, value_r, value_g, value_b); bag++; }
    if (g->hero_crest) { col_line(&R, "Hero Crest", value_r, value_g, value_b); bag++; }
    if (g->page[P_GLORY_CREST]) { col_line(&R, "Glory Crest", value_r, value_g, value_b); bag++; }
    if (g->page[0x9A]) { col_line(&R, "Elf Crest", value_r, value_g, value_b); bag++; }
    if (g->page[0xA0]) { snprintf(buf, sizeof buf, "Tears  %u", g->page[0xA0]); col_line(&R, buf, value_r, value_g, value_b); bag++; }
    for (int i = 0; i < 5; i++) {
        int id = g->page[0xA1 + i];
        if (id < 1 || id > 5) continue;
        join_name(name, sizeof name, ITEM_NAME[id][0], ITEM_NAME[id][1]);
        col_line(&R, name, value_r, value_g, value_b);
        bag++;
    }
    if (!bag) col_line(&R, "empty", label_r, label_g, label_b);
    int pots = 0;
    for (int i = 0; i < 5; i++) {
        int id = g->page[P_POTIONS + i];
        if (id < 1 || id > 8) continue;
        if (!pots) col_line(&R, "Potions", 232, 206, 130);
        join_name(name, sizeof name, POTION_NAME[id][0], POTION_NAME[id][1]);
        col_line(&R, name, value_r, value_g, value_b);
        pots++;
    }

    R.y += 4;
    col_line(&R, "Bestiary", 232, 206, 130);
    uint32_t total = 0;
    int shown = 0;
    if (side) {
        for (int c = 0; c < RPG_CAVERNS; c++)
            for (int k = 0; k < RPG_CLASSES; k++) {
                uint32_t n = side->kills[c][k];
                if (!n) continue;
                total += n;
                if (shown >= 8 || R.y + 8 > R.y1) { shown++; continue; }
                snprintf(buf, sizeof buf, "C%d %-12s %u", c + 1, beast_name(c, k), n);
                col_line(&R, buf, value_r, value_g, value_b);
                shown++;
            }
    }
    if (!total) col_line(&R, "No foes yet", label_r, label_g, label_b);
    else {
        snprintf(buf, sizeof buf, "Total  %u", total);
        col_line(&R, buf, label_r, label_g, label_b);
    }
}

void rpg_canvas_fill(const RpgCanvas *c, int x, int y, int rw, int rh, int r, int g, int b, int a)
{
    if (!c || !c->px) return;
    int sc = c->scale > 0 ? c->scale : 1;
    fill_rect(c->px, c->w, c->h, x * sc, y * sc, rw * sc, rh * sc, r, g, b, a);
}

void rpg_canvas_stroke(const RpgCanvas *c, int x, int y, int rw, int rh, int t, int r, int g, int b)
{
    if (!c || !c->px) return;
    int sc = c->scale > 0 ? c->scale : 1;
    stroke_rect(c->px, c->w, c->h, x * sc, y * sc, rw * sc, rh * sc, t * sc, r, g, b);
}

int rpg_canvas_text(const RpgCanvas *c, int sx, int sy, const char *s, int r, int g, int b)
{
    if (!c || !c->px) return 0;
    int sc = c->scale > 0 ? c->scale : 1;
    return draw_text(c->px, c->w, c->h, sc, sx, sy, s, r, g, b);
}

int rpg_canvas_text_fit(const RpgCanvas *c, int sx, int sy, int max_w, const char *s, int r, int g, int b)
{
    char buf[96];
    int n = 0, w = 0;
    if (!s) s = "";
    if (max_w < 6) return 0;
    for (; s[n] && n < (int)sizeof buf - 1; n++) {
        int adv = s[n] == ' ' ? 4 : 6;
        if (w + adv > max_w) break;
        buf[n] = s[n];
        w += adv;
    }
    buf[n] = 0;
    return rpg_canvas_text(c, sx, sy, buf, r, g, b);
}

int rpg_canvas_text_width(const char *s) { return text_width(s); }

static void draw_tab_hint(uint8_t *px, int w, int h, int scale, int skills_on, int charms_on)
{
    int bw = w / (scale > 0 ? scale : 1);
    int bh = h / (scale > 0 ? scale : 1);
    int zx, zy, zw, zh;
    skills_zoom_box(bw, bh, &zx, &zy, &zw, &zh);
    if (zw < 40 || zh < 16) return;
    const char *bar = (skills_on && charms_on) ? "1 Overview  2 Skills  3 Charms"
                    : skills_on ? "1 Overview  2 Skills"
                    : "1 Overview  2 Charms";
    int ty = zy + zh - 10;
    fill_rect(px, w, h, zx * scale, ty * scale, zw * scale, 10 * scale, 10, 14, 24, 230);
    draw_text(px, w, h, scale, zx + 4, ty + 1, bar, 232, 206, 130);
}

const uint8_t *rpg_paint(const uint8_t *rgb, int w, int h, const RpgView *v)
{
    if (!rgb || !v || w <= 0 || h <= 0 || (!v->hud && !v->page)) return rgb;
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
    int scale = v->scale > 0 ? v->scale : 1;
    if (v->hud && v->g) draw_hud(buf, w, h, scale, v->g);
    if (v->page && v->g) {
        int skills_tab = v->skills_on ? 1 : -1;
        int charms_tab = v->charms_on ? (v->skills_on ? 2 : 1) : -1;
        RpgCanvas cv = { buf, w, h, scale };
        if (v->tab == skills_tab && v->side)
            skills_paint(&cv, &v->side->skills, v->g, v->charms_on);
        else if (v->tab == charms_tab && v->side)
            charms_paint(&cv, &v->side->charms, v->g, v->skills_on);
        else {
            draw_page(buf, w, h, scale, v->g, v->side);
            if (v->skills_on || v->charms_on)
                draw_tab_hint(buf, w, h, scale, v->skills_on, v->charms_on);
        }
    }
    return buf;
}
