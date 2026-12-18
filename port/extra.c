/* extra.c — the extra-spell / extra-weapon catalogue.
 *
 * See extra.h.  The original seven spells and six swords are not in here.
 * Every entry point returns immediately when the feature is off, and the
 * off path does not touch the RNG, the player page or the hit bytes. */
#include "extra.h"
#include "player.h"
#include "skills.h"
#include "audio.h"
#include "hd.h"
#include "monsters_ext.h"
#include "sar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "extra_builtin.inc"

#define MAX_SPELL  24
#define MAX_SWORD  12
#define MAX_SHIELD  8

enum {
    BE_BOLT, BE_ARC, BE_RAIN, BE_SPREAD, BE_BURST, BE_CHAIN, BE_HOMING, BE_HEAL, BE_WARD
};
enum { EFF_NONE, EFF_SPARK, EFF_LEECH };

typedef struct {
    int id, behavior, damage, life, sprite, maxc, price, town;
    int heal, ward, radius, pierce, fly;
    char name[16], blurb[80];
} SpellDef;

typedef struct {
    int id, base, section, price, town, effect, spark, spark_life;
    char name[16], line2[16], blurb[80], label[32];
} SwordDef;

typedef struct {
    int id, hp, holy, price, town;
    char name[16], line2[16], blurb[80], label[32];
} ShieldDef;

typedef struct { uint8_t learned, count, maxc; } SpellSt;

static SpellDef  spells[MAX_SPELL];   static int nspell;
static SwordDef  swords[MAX_SWORD];   static int nsword;
static ShieldDef shields[MAX_SHIELD]; static int nshield;
static SpellSt   sst[32];
static int enabled;
static int vanilla_sword, held_sword;
static int vanilla_shield, held_shield;
static uint16_t vanilla_shp, vanilla_smax;
static int vanilla_magic, held_magic;
static int ward_left;
static int spark_latch;
static uint8_t hit_dmg;
static Magic fx;
static int fx_life, fx_dmg, fx_sprite;

/* Facing index matches shots.c MAGIC_CELLS: [0] left (8C8D), [1] right (8C81). */
static const uint8_t CELLS[2][7][12] = {
  {
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
    {0x73,0x74,0x75,0x76, 0x77,0x78,0x79,0x7A, 0x7B,0x7C,0x7D,0x7E},
    {0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72, 0x73,0x74,0x75,0x76},
    {0x73,0x74,0x75,0x76, 0x77,0x78,0x79,0x7A, 0x7B,0x7C,0x7D,0x7E},
    {0x73,0x74,0x75,0x76, 0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E},
    {0x73,0x74,0x75,0x76, 0x77,0x78,0x79,0x7A, 0x7B,0x7C,0x7D,0x7E},
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
  },
  {
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
    {0x67,0x68,0x69,0x6A, 0x6F,0x70,0x71,0x72, 0x73,0x74,0x75,0x76},
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
    {0x73,0x74,0x75,0x76, 0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E},
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
    {0x67,0x68,0x69,0x6A, 0x6B,0x6C,0x6D,0x6E, 0x6F,0x70,0x71,0x72},
  },
};

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

static void copy_s(char *d, size_t n, const char *s)
{
    if (n == 0) return;
    snprintf(d, n, "%s", s ? s : "");
}

static int beh_of(const char *s)
{
    if (!strcmp(s, "arc")) return BE_ARC;
    if (!strcmp(s, "rain")) return BE_RAIN;
    if (!strcmp(s, "spread")) return BE_SPREAD;
    if (!strcmp(s, "burst")) return BE_BURST;
    if (!strcmp(s, "chain")) return BE_CHAIN;
    if (!strcmp(s, "homing")) return BE_HOMING;
    if (!strcmp(s, "heal")) return BE_HEAL;
    if (!strcmp(s, "ward")) return BE_WARD;
    return BE_BOLT;
}

static int eff_of(const char *s)
{
    if (!strcmp(s, "spark")) return EFF_SPARK;
    if (!strcmp(s, "leech")) return EFF_LEECH;
    return EFF_NONE;
}

static void make_label(char *out, size_t n, const char *a, const char *b)
{
    snprintf(out, n, "%s%s%s", a, (b && b[0]) ? " " : "", b ? b : "");
}

static SpellDef *spell_by_id(int id)
{
    for (int i = 0; i < nspell; i++) if (spells[i].id == id) return &spells[i];
    return NULL;
}
static SwordDef *sword_by_id(int id)
{
    for (int i = 0; i < nsword; i++) if (swords[i].id == id) return &swords[i];
    return NULL;
}
static ShieldDef *shield_by_id(int id)
{
    for (int i = 0; i < nshield; i++) if (shields[i].id == id) return &shields[i];
    return NULL;
}

/* ---------------------------------------------------------------- catalogue */

static void commit_spell(SpellDef *s)
{
    if (s->id < 8 || s->id > 31 || !s->name[0]) return;
    if (s->sprite < 1 || s->sprite > 7) s->sprite = 2;
    if (s->maxc < 1) s->maxc = 1;
    if (s->maxc > 255) s->maxc = 255;
    if (s->life < 1) s->life = 1;
    if (s->radius < 1) s->radius = 1;
    SpellDef *d = spell_by_id(s->id);
    if (!d) {
        if (nspell >= MAX_SPELL) return;
        d = &spells[nspell++];
    }
    *d = *s;
}

static void commit_sword(SwordDef *s)
{
    if (s->id < 7 || s->id > 22 || !s->name[0]) return;
    if (s->section < 0 || s->section > 2) s->section = 0;
    if (s->base < 1) s->base = 1;
    if (s->spark < 1) s->spark = 4;
    if (s->spark_life < 1) s->spark_life = 5;
    make_label(s->label, sizeof s->label, s->name, s->line2);
    SwordDef *d = sword_by_id(s->id);
    if (!d) {
        if (nsword >= MAX_SWORD) return;
        d = &swords[nsword++];
    }
    *d = *s;
}

static void commit_shield(ShieldDef *s)
{
    if (s->id < 7 || s->id > 14 || !s->name[0]) return;
    if (s->hp < 1) s->hp = 1;
    if (s->holy < 1) s->holy = 80;
    make_label(s->label, sizeof s->label, s->name, s->line2);
    ShieldDef *d = shield_by_id(s->id);
    if (!d) {
        if (nshield >= MAX_SHIELD) return;
        d = &shields[nshield++];
    }
    *d = *s;
}

int extra_parse(const char *text)
{
    if (!text) return 0;
    int n = 0, kind = 0;
    SpellDef sp; SwordDef sw; ShieldDef sh;
    memset(&sp, 0, sizeof sp); memset(&sw, 0, sizeof sw); memset(&sh, 0, sizeof sh);
    sp.sprite = 2; sp.maxc = 4; sp.life = 8; sp.pierce = 1; sp.radius = 6; sp.fly = 4; sp.town = 1;
    sw.section = 0; sw.town = 1; sw.spark = 4; sw.spark_life = 5;
    sh.town = 1; sh.holy = 80;
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t raw = eol ? (size_t)(eol - p) : strlen(p);
        char line[256];
        if (raw >= sizeof line) raw = sizeof line - 1;
        memcpy(line, p, raw); line[raw] = 0;
        p = eol ? eol + 1 : p + raw;
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        if (*s == '[') {
            if (kind == 1) { commit_spell(&sp); n++; }
            else if (kind == 2) { commit_sword(&sw); n++; }
            else if (kind == 3) { commit_shield(&sh); n++; }
            kind = 0;
            memset(&sp, 0, sizeof sp); memset(&sw, 0, sizeof sw); memset(&sh, 0, sizeof sh);
            sp.sprite = 2; sp.maxc = 4; sp.life = 8; sp.pierce = 1; sp.radius = 6; sp.fly = 4; sp.town = 1;
            sw.section = 0; sw.town = 1; sw.spark = 4; sw.spark_life = 5;
            sh.town = 1; sh.holy = 80;
            if (!strncmp(s, "[spell]", 7)) kind = 1;
            else if (!strncmp(s, "[sword]", 7)) kind = 2;
            else if (!strncmp(s, "[shield]", 8)) kind = 3;
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq || !kind) continue;
        *eq = 0;
        char *key = trim(s), *val = trim(eq + 1);
        int iv = 0; int have = 0;
        if (*val) { char *e = NULL; long x = strtol(val, &e, 10); if (e && e != val && !*e) { iv = (int)x; have = 1; } }
        if (kind == 1) {
            if (!strcmp(key, "id") && have) sp.id = iv;
            else if (!strcmp(key, "name")) copy_s(sp.name, sizeof sp.name, val);
            else if (!strcmp(key, "behavior")) sp.behavior = beh_of(val);
            else if (!strcmp(key, "damage") && have) sp.damage = iv;
            else if (!strcmp(key, "life") && have) sp.life = iv;
            else if (!strcmp(key, "sprite") && have) sp.sprite = iv;
            else if (!strcmp(key, "max") && have) sp.maxc = iv;
            else if (!strcmp(key, "price") && have) sp.price = iv;
            else if (!strcmp(key, "town") && have) sp.town = iv;
            else if (!strcmp(key, "heal") && have) sp.heal = iv;
            else if (!strcmp(key, "ward") && have) sp.ward = iv;
            else if (!strcmp(key, "radius") && have) sp.radius = iv;
            else if (!strcmp(key, "pierce") && have) sp.pierce = iv;
            else if (!strcmp(key, "fly") && have) sp.fly = iv;
            else if (!strcmp(key, "blurb")) copy_s(sp.blurb, sizeof sp.blurb, val);
        } else if (kind == 2) {
            if (!strcmp(key, "id") && have) sw.id = iv;
            else if (!strcmp(key, "name")) copy_s(sw.name, sizeof sw.name, val);
            else if (!strcmp(key, "line2")) copy_s(sw.line2, sizeof sw.line2, val);
            else if (!strcmp(key, "base") && have) sw.base = iv;
            else if (!strcmp(key, "section") && have) sw.section = iv;
            else if (!strcmp(key, "price") && have) sw.price = iv;
            else if (!strcmp(key, "town") && have) sw.town = iv;
            else if (!strcmp(key, "effect")) sw.effect = eff_of(val);
            else if (!strcmp(key, "spark") && have) sw.spark = iv;
            else if (!strcmp(key, "blurb")) copy_s(sw.blurb, sizeof sw.blurb, val);
        } else if (kind == 3) {
            if (!strcmp(key, "id") && have) sh.id = iv;
            else if (!strcmp(key, "name")) copy_s(sh.name, sizeof sh.name, val);
            else if (!strcmp(key, "line2")) copy_s(sh.line2, sizeof sh.line2, val);
            else if (!strcmp(key, "hp") && have) sh.hp = iv;
            else if (!strcmp(key, "holy") && have) sh.holy = iv;
            else if (!strcmp(key, "price") && have) sh.price = iv;
            else if (!strcmp(key, "town") && have) sh.town = iv;
            else if (!strcmp(key, "blurb")) copy_s(sh.blurb, sizeof sh.blurb, val);
        }
    }
    if (kind == 1) { commit_spell(&sp); n++; }
    else if (kind == 2) { commit_sword(&sw); n++; }
    else if (kind == 3) { commit_shield(&sh); n++; }
    return n;
}

int extra_load_file(const char *path)
{
    if (!path || !path[0]) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long n = ftell(f);
    if (n < 0 || n > 64 * 1024) { fclose(f); return 0; }
    rewind(f);
    char *buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return 0; }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    int rec = extra_parse(buf);
    free(buf);
    return rec;
}

void extra_reset(void)
{
    memset(spells, 0, sizeof spells); nspell = 0;
    memset(swords, 0, sizeof swords); nsword = 0;
    memset(shields, 0, sizeof shields); nshield = 0;
    memset(sst, 0, sizeof sst);
    enabled = 0;
    vanilla_sword = held_sword = 0;
    vanilla_shield = held_shield = 0;
    vanilla_shp = vanilla_smax = 0;
    vanilla_magic = held_magic = 0;
    ward_left = spark_latch = 0;
    hit_dmg = 0;
    memset(&fx, 0, sizeof fx);
    fx_life = fx_dmg = fx_sprite = 0;
    extra_parse(EXTRA_BUILTIN);
}

int extra_enabled(void) { return enabled; }

void extra_set_enabled(int on)
{
    if (!nspell) extra_parse(EXTRA_BUILTIN);
    enabled = on ? 1 : 0;
    if (!enabled) { ward_left = 0; fx.live = 0; hit_dmg = 0; spark_latch = 0; }
}

/* ---------------------------------------------------------------- names */

int extra_spell_known(int id) { return spell_by_id(id) != NULL; }
const char *extra_spell_name(int id) { SpellDef *d = spell_by_id(id); return d ? d->name : NULL; }
const char *extra_sword_name(int id, int line)
{
    SwordDef *d = sword_by_id(id);
    if (!d) return NULL;
    return line ? d->line2 : d->name;
}
int extra_sword_base(int id)
{
    SwordDef *d = sword_by_id(id);
    return d ? d->base : 0;
}
const char *extra_shield_name(int id, int line)
{
    ShieldDef *d = shield_by_id(id);
    if (!d) return NULL;
    return line ? d->line2 : d->name;
}
int extra_spell_icon(int id)
{
    SpellDef *d = spell_by_id(id);
    int s = d ? d->sprite : 2;
    if (s < 1) s = 1;
    if (s > 7) s = 7;
    return s - 1;
}
int extra_sword_icon(int id)
{
    SwordDef *d = sword_by_id(id);
    int sec = d ? d->section : 0;
    return sec <= 0 ? 2 : sec == 1 ? 3 : 5;   /* Spirit, Knight, Enchantment pictures */
}
int extra_shield_icon(int id) { (void)id; return 5; }
int extra_sword_section(int id)
{
    if (!enabled) return -1;
    SwordDef *d = sword_by_id(id);
    return d ? d->section : -1;
}
int extra_magic_charges(const Game *g)
{
    if (!g || g->magic_sel < 8 || g->magic_sel > 31) return 0;
    return sst[g->magic_sel].count;
}
int extra_charges_of(int id) { return (id >= 8 && id <= 31) ? sst[id].count : 0; }
int extra_max_of(int id) { return (id >= 8 && id <= 31) ? sst[id].maxc : 0; }

uint8_t extra_spell_hit_damage(void) { return enabled ? hit_dmg : 0; }

uint8_t extra_sword_damage(const Game *g)
{
    if (!enabled || !g || g->sword < 7) return 0;
    SwordDef *d = sword_by_id(g->sword);
    if (!d) return 0;
    unsigned v = (unsigned)d->base + (g->level >> 1);
    if (v > 255) return 255;
    v *= (unsigned)g->attack_bonus + 1;
    if (v > 255) v = 255;
    if (g->attack_type == 2) { v *= 2; if (v > 255) v = 255; }
    return (uint8_t)v;
}

/* ---------------------------------------------------------------- projectiles */

int extra_cells(int sprite, int dir, int anim, uint8_t out[4])
{
    if (sprite < 1 || sprite > 7) sprite = 2;
    int face = (dir & 1) ? 1 : 0;
    int fr = anim % 3; if (fr < 0) fr = 0;
    const uint8_t *l = CELLS[face][sprite - 1] + 4 * fr;
    for (int i = 0; i < 4; i++) out[i] = l[i];
    return 1;
}

int extra_sprite_cells(const Game *g, const Magic *m, uint8_t out[4])
{
    SpellDef *d = g ? spell_by_id(g->magic_sel) : NULL;
    return extra_cells(d ? d->sprite : 2, m->dir, m->anim, out);
}

int extra_fx_copy(Magic *m, int *sprite)
{
    if (!enabled || !fx.live || !m) return 0;
    *m = fx;
    if (sprite) *sprite = fx_sprite ? fx_sprite : 2;
    return 1;
}

static int map_w(const Game *g) { return (g->map && g->map->width > 0) ? g->map->width : 1; }

static int wrap_col(int c, int w)
{
    if (w <= 0) return 0;
    while (c < 0) c += w;
    while (c >= w) c -= w;
    return c;
}

static int col_dist(int a, int b, int w)
{
    int d = a - b;
    if (d < 0) d = -d;
    if (w > 0 && w - d < d) d = w - d;
    return d;
}

static int row_dist(int a, int b)
{
    int d = (a - b) & 63;
    if (d & 32) d = 64 - d;
    return d;
}

static int foe(const MapObj *o)
{
    if (!o || o->col == 0xFFFF) return 0;
    if (o->type & 0x38) return 0;
    if (!o->hp) return 0;
    return 1;
}

static void mark_foe(Game *g, MapObj *o, int dmg)
{
    if (!foe(o) || (o->hit & 0x20)) return;
    if (dmg < 1) dmg = 1;
    if (dmg > 255) dmg = 255;
    hit_dmg = (uint8_t)dmg;
    o->hit = (uint8_t)((o->hit & 0xE0) | 0x40 | EXTRA_HIT_SRC);
    g->magic_hit_any = 0xFF;
}

static int cols_touch(int c0, int n0, int c1, int n1, int w)
{
    for (int i = 0; i < n0; i++) {
        int a = wrap_col(c0 + i, w);
        for (int j = 0; j < n1; j++)
            if (a == wrap_col(c1 + j, w)) return 1;
    }
    return 0;
}

static int rows_touch(int r0, int n0, int r1, int n1)
{
    for (int i = 0; i < n0; i++)
        for (int j = 0; j < n1; j++)
            if (((r0 + i) & 63) == ((r1 + j) & 63)) return 1;
    return 0;
}

/* A bolt's 3x3 centred on (col, row) against a 2x2 enemy. */
static int bolt_hits(const Game *g, int col, int row, const MapObj *o)
{
    int w = map_w(g);
    return cols_touch(col - 1, 3, (int)o->col, 2, w) && rows_touch(row - 1, 3, o->row, 2);
}

static int hit_at(Game *g, int col, int row, int dmg)
{
    int n = 0;
    int lim = g->nobj < MAX_OBJS ? g->nobj : MAX_OBJS;
    for (int i = 0; i < lim; i++) {
        MapObj *o = &g->obj[i];
        if (!foe(o) || (o->hit & 0x60)) continue;
        if (!bolt_hits(g, col, row, o)) continue;
        mark_foe(g, o, dmg);
        n++;
    }
    return n;
}

static void move_horiz(Game *g, Magic *m)
{
    int w = map_w(g);
    int step = (m->dir & 1) ? 2 : -2;
    m->col = (uint16_t)wrap_col((int)m->col + step, w);
    m->anim = (uint8_t)((m->anim + 1) % 3);
}

static void steer(Game *g, Magic *m)
{
    int w = map_w(g);
    int best = 99, brow = -1;
    int right = (m->dir & 1) != 0;
    int lim = g->nobj < MAX_OBJS ? g->nobj : MAX_OBJS;
    for (int i = 0; i < lim; i++) {
        MapObj *o = &g->obj[i];
        if (!foe(o)) continue;
        int along = (int)o->col - (int)m->col;
        if (along < 0) along += w;
        if (!right) along = w - along;
        if (along <= 0 || along > w / 2 || along > 16) continue;
        int rd = row_dist(m->row, o->row);
        if (rd > 8) continue;
        int sc = along + rd;
        if (sc < best) { best = sc; brow = o->row; }
    }
    if (brow < 0 || brow == m->row) return;
    int d = (brow - m->row) & 63;
    m->row = (uint8_t)((m->row + (d <= 32 ? 1 : -1)) & 63);
}

static void chain_from(Game *g, int col, int row, int radius, int dmg)
{
    int w = map_w(g);
    int best = radius + 1, bi = -1;
    int lim = g->nobj < MAX_OBJS ? g->nobj : MAX_OBJS;
    for (int i = 0; i < lim; i++) {
        MapObj *o = &g->obj[i];
        if (!foe(o) || (o->hit & 0x60)) continue;
        int sc = col_dist(col, (int)o->col, w) + row_dist(row, o->row);
        if (sc < 1 || sc > radius || sc >= best) continue;
        best = sc; bi = i;
    }
    if (bi >= 0) mark_foe(g, &g->obj[bi], dmg);
}

static void spawn_bolt(Game *g, Magic *m, int row_off)
{
    memset(m, 0, sizeof *m);
    m->live = 1;
    m->dir = (uint8_t)((g->hero_flags & 1) ? 0 : 1);
    m->row = (uint8_t)(((g->crouching & 1) + g->hero_scr_row + g->scroll_row + row_off) & 63);
    int c = g->hero_scr_col + 4 + (m->dir ? 0 : 1) + g->scroll_col;
    m->col = (uint16_t)wrap_col(c, map_w(g));
}

static void end_spell(Game *g)
{
    for (int i = 0; i < 4; i++) g->magic[i].live = 0;
    g->magic_active = 0;
}

static void cast_spell(Game *g, SpellDef *d)
{
    g->magic_casts++;
    for (int i = 0; i < 4; i++) g->magic[i].live = 0;
    hit_dmg = (uint8_t)(d->damage < 0 ? 0 : d->damage > 255 ? 255 : d->damage);
    if (d->behavior == BE_HEAL) {
        unsigned hp = (unsigned)g->hp + (unsigned)(d->heal > 0 ? d->heal : 0);
        if (g->max_hp && hp > g->max_hp) hp = g->max_hp;
        if (hp > 65535) hp = 65535;
        g->hp = (uint16_t)hp;
        monsters_ext_on_heal(g);                 /* Cura clears statuses; no-op when elemental status is off */
        g->magic_active = 0;
        return;
    }
    if (d->behavior == BE_WARD) {
        ward_left = d->ward > 0 ? d->ward : 1;
        g->magic_active = 0;
        return;
    }
    if (d->behavior == BE_BURST) {
        int hc = wrap_col(g->scroll_col + g->hero_scr_col + 4, map_w(g));
        int hr = (g->hero_scr_row + g->scroll_row) & 63;
        int lim = g->nobj < MAX_OBJS ? g->nobj : MAX_OBJS;
        for (int i = 0; i < lim; i++) {
            MapObj *o = &g->obj[i];
            if (!foe(o)) continue;
            if (col_dist(hc, (int)o->col, map_w(g)) > 18) continue;
            if (row_dist(hr, o->row) > 12) continue;
            mark_foe(g, o, d->damage);
        }
        g->magic_active = 0;
        return;
    }
    g->magic_active = 0xFF;
    if (d->behavior == BE_RAIN) {
        for (int k = 0; k < 4; k++) {
            Magic *m = &g->magic[k];
            memset(m, 0, sizeof *m);
            m->live = 1;
            m->dir = 1;
            m->col = (uint16_t)wrap_col(g->scroll_col + 6 * (4 - k) + 2, map_w(g));
            m->row = (uint8_t)((g->scroll_row - 3 - (k & 3)) & 63);
        }
        return;
    }
    if (d->behavior == BE_SPREAD) {
        spawn_bolt(g, &g->magic[0], -2);
        spawn_bolt(g, &g->magic[1], 0);
        spawn_bolt(g, &g->magic[2], 2);
        return;
    }
    spawn_bolt(g, &g->magic[0], 0);
}

void extra_magic_input(Game *g)
{
    if (!enabled || !g || g->magic_sel < 8) return;
    SpellDef *d = spell_by_id(g->magic_sel);
    if (!d) return;
    if (g->casting) {
        g->cast_timer = (uint8_t)(g->cast_timer + 2);
        if (g->cast_timer != 4) { if (g->cast_timer >= 6) g->casting = 0; return; }
        if (g->magic_sel > 31 || !sst[g->magic_sel].count) return;
        sst[g->magic_sel].count--;
        if (skills_after_cast(g)) extra_refund_one(g);
        SFX_SET(g->sfx_request, 0x18);
        g->magic_active = 0xFF;
        cast_spell(g, d);
        return;
    }
    if (!g->btn2_edge) return;
    g->btn1_edge = g->btn2_edge = 0;
    if (g->attacking || g->magic_active) return;
    g->cast_timer = 0; g->casting = 0xFF; SFX_SET(g->sfx_request, 0x17);
}

static void update_flight(Game *g, SpellDef *d)
{
    Magic *m0 = &g->magic[0];
    if (++m0->age >= d->life) { end_spell(g); return; }
    int nbolt = (d->behavior == BE_RAIN) ? 4 : (d->behavior == BE_SPREAD) ? 3 : 1;
    int any = 0;
    for (int i = 0; i < nbolt; i++) {
        Magic *m = &g->magic[i];
        if (!m->live) continue;
        if (d->behavior == BE_RAIN) {
            m->row = (uint8_t)((m->row + 2) & 63);
            m->anim = (uint8_t)((m->anim + 1) % 3);
        } else if (d->behavior == BE_ARC && m0->age >= d->fly) {
            m->row = (uint8_t)((m->row + 1) & 63);
            m->anim = (uint8_t)((m->anim + 1) % 3);
        } else {
            if (d->behavior == BE_HOMING) steer(g, m);
            move_horiz(g, m);
        }
        int hits = hit_at(g, m->col, m->row, d->damage);
        if (d->behavior == BE_CHAIN && hits) chain_from(g, m->col, m->row, d->radius, d->damage);
        if (!d->pierce && hits) m->live = 0;
        if (m->live) any = 1;
    }
    if (!any) end_spell(g);
}

static void tick_fx(Game *g)
{
    if (!fx.live) return;
    if (++fx.age >= fx_life) { fx.live = 0; return; }
    move_horiz(g, &fx);
    hit_at(g, fx.col, fx.row, fx_dmg);
}

void extra_tick(Game *g)
{
    if (!enabled || !g) return;
    if (ward_left > 0) ward_left--;
    if (!g->attacking) spark_latch = 0;
    tick_fx(g);
    if (g->magic_sel > 7 && g->magic_active) {
        SpellDef *d = spell_by_id(g->magic_sel);
        if (d && d->behavior != BE_HEAL && d->behavior != BE_WARD && d->behavior != BE_BURST)
            update_flight(g, d);
        else if (!d) end_spell(g);
    }
}

unsigned extra_mitigate(const Game *g, unsigned dmg)
{
    (void)g;
    if (!enabled || !ward_left || dmg < 2) return dmg;
    return dmg >> 1;
}

void extra_sword_swing(Game *g)
{
    if (!enabled || !g || !g->attacking || spark_latch) return;
    SwordDef *d = sword_by_id(g->sword);
    if (!d || d->effect != EFF_SPARK) return;
    spark_latch = 1;
    spawn_bolt(g, &fx, 0);
    fx_life = d->spark_life;
    fx_dmg = d->spark;
    fx_sprite = 2;
    fx.age = 0;
}

void extra_on_sword_hit(Game *g)
{
    if (!enabled || !g) return;
    SwordDef *d = sword_by_id(g->sword);
    if (!d || d->effect != EFF_LEECH) return;
    if (g->max_hp && g->hp < g->max_hp) g->hp++;
    else if (!g->max_hp && g->hp < 65535) g->hp++;
}

/* ---------------------------------------------------------------- charges */

void extra_learn_id(Game *g, int spell_id)
{
    if (!enabled || !g) return;
    SpellDef *d = spell_by_id(spell_id);
    if (!d || spell_id < 8 || spell_id > 31) return;
    sst[spell_id].learned = 1;
    sst[spell_id].maxc = (uint8_t)(d->maxc > 255 ? 255 : d->maxc);
    sst[spell_id].count = sst[spell_id].maxc;
    if (g->magic_sel >= 1 && g->magic_sel <= 7) vanilla_magic = g->magic_sel;
    g->magic_sel = (uint8_t)spell_id;
    g->page[0x9D] = (uint8_t)spell_id;
    g->hud_panels |= 1;
    held_magic = spell_id;
}

static void refill_learned(void)
{
    for (int id = 8; id <= 31; id++)
        if (sst[id].learned) sst[id].count = sst[id].maxc;
}

int extra_refund_one(Game *g)
{
    if (!enabled || !g || g->magic_sel < 8 || g->magic_sel > 31) return 0;
    if (!sst[g->magic_sel].learned) return 0;
    if (sst[g->magic_sel].count >= sst[g->magic_sel].maxc) return 0;
    sst[g->magic_sel].count++;
    return 1;
}

int extra_refill_selected(Game *g)
{
    if (!enabled || !g || g->magic_sel < 8 || g->magic_sel > 31) return 0;
    if (!sst[g->magic_sel].learned) return 1;
    sst[g->magic_sel].count = sst[g->magic_sel].maxc;
    return 1;
}

void extra_refill_all(Game *g) { (void)g; if (enabled) refill_learned(); }

void extra_on_level_up(Game *g) { extra_refill_all(g); }

int extra_holy_water(Game *g)
{
    if (!enabled || !g || g->shield < 7) return 0;
    ShieldDef *d = shield_by_id(g->shield);
    if (!d) return 0;
    unsigned mx = (unsigned)(g->page[P_SHIELD_MAX] | (g->page[P_SHIELD_MAX + 1] << 8));
    if (!mx) mx = (unsigned)d->hp;
    unsigned hp = (unsigned)g->shield_hp + (unsigned)d->holy;
    if (hp > mx) hp = mx;
    g->shield_hp = (uint16_t)hp;
    return 1;
}

void extra_note_magic(Game *g)
{
    if (!enabled || !g) return;
    if (g->magic_sel >= 1 && g->magic_sel <= 7) { vanilla_magic = g->magic_sel; held_magic = 0; }
    else if (g->magic_sel > 7) held_magic = g->magic_sel;
}

void extra_note_vanilla_sword(Game *g)
{
    if (!enabled || !g) return;
    held_sword = 0;
    if (g->sword >= 1 && g->sword <= 6) vanilla_sword = g->sword;
}

void extra_note_vanilla_shield(Game *g)
{
    if (!enabled || !g) return;
    held_shield = 0;
    if (g->shield <= 6) vanilla_shield = g->shield;
}

void extra_buy_sword(Game *g, int sword_id)
{
    if (!enabled || !g || !sword_by_id(sword_id)) return;
    if (g->sword >= 1 && g->sword <= 6) vanilla_sword = g->sword;
    held_sword = sword_id;
    g->sword = (uint8_t)sword_id;
    g->page[0x92] = (uint8_t)sword_id;
}

void extra_buy_shield(Game *g, int shield_id)
{
    if (!enabled || !g) return;
    ShieldDef *d = shield_by_id(shield_id);
    if (!d) return;
    if (g->shield <= 6) {
        vanilla_shield = g->shield;
        vanilla_shp = g->shield_hp;
        vanilla_smax = (uint16_t)(g->page[P_SHIELD_MAX] | (g->page[P_SHIELD_MAX + 1] << 8));
    }
    held_shield = shield_id;
    g->shield = (uint8_t)shield_id;
    g->page[0x93] = (uint8_t)shield_id;
    g->shield_hp = (uint16_t)d->hp;
    g->page[P_SHIELD_MAX] = (uint8_t)d->hp;
    g->page[P_SHIELD_MAX + 1] = (uint8_t)(d->hp >> 8);
    g->hud_panels |= 2;
}

int extra_list_spells(const Game *g, uint8_t *dst, int n, int cap)
{
    (void)g;
    if (!enabled || !dst) return n;
    for (int i = 0; i < nspell && n < cap; i++) {
        int id = spells[i].id;
        if (id >= 8 && id <= 31 && sst[id].learned) dst[n++] = (uint8_t)id;
    }
    return n;
}

/* ---------------------------------------------------------------- shop rows */

static int sword_row(int id) { return 16 + id - 7; }
static int shield_row(int id) { return 6 + id - 7; }

void extra_append_gear(int shields_menu, int town, const Game *g, uint8_t *list, int *n, int cap)
{
    if (!enabled || !list || !n) return;
    if (!shields_menu) {
        for (int i = 0; i < nsword && *n < cap; i++) {
            if (town < swords[i].town) continue;
            if (g && g->sword == swords[i].id) continue;
            list[(*n)++] = (uint8_t)sword_row(swords[i].id);
        }
        for (int i = 0; i < nspell && *n < cap; i++) {
            int id = spells[i].id;
            if (id < 8 || id > 31 || town < spells[i].town) continue;
            if (sst[id].learned && sst[id].count >= sst[id].maxc) continue;
            list[(*n)++] = (uint8_t)(32 + i);
        }
    } else {
        for (int i = 0; i < nshield && *n < cap; i++) {
            if (town < shields[i].town) continue;
            if (g && g->shield == shields[i].id) continue;
            list[(*n)++] = (uint8_t)shield_row(shields[i].id);
        }
    }
}

int extra_is_spell_row(int zero_based) { return enabled && zero_based >= 32 && zero_based - 32 < nspell; }

int extra_spell_id_from_row(int zero_based)
{
    if (!extra_is_spell_row(zero_based)) return 0;
    return spells[zero_based - 32].id;
}

static const char *label_for_menu(int menu_id)
{
    if (!enabled) return NULL;
    if (menu_id >= 32) {
        int i = menu_id - 32;
        return (i >= 0 && i < nspell) ? spells[i].name : NULL;
    }
    if (menu_id >= 16 && menu_id < 32) {
        SwordDef *d = sword_by_id(menu_id - 16 + 7);
        return d ? d->label : NULL;
    }
    if (menu_id >= 12 && menu_id < 16) {
        ShieldDef *d = shield_by_id(menu_id - 12 + 7);
        return d ? d->label : NULL;
    }
    return NULL;
}

const char *extra_menu_label(int menu_id) { return label_for_menu(menu_id); }

const char *extra_menu_blurb(int menu_id)
{
    if (!enabled) return NULL;
    if (menu_id >= 32) {
        int i = menu_id - 32;
        if (i < 0 || i >= nspell) return NULL;
        return spells[i].blurb[0] ? spells[i].blurb : spells[i].name;
    }
    if (menu_id >= 16 && menu_id < 32) {
        SwordDef *d = sword_by_id(menu_id - 16 + 7);
        return (d && d->blurb[0]) ? d->blurb : NULL;
    }
    if (menu_id >= 12 && menu_id < 16) {
        ShieldDef *d = shield_by_id(menu_id - 12 + 7);
        return (d && d->blurb[0]) ? d->blurb : NULL;
    }
    return NULL;
}

int extra_row_price(int shields_menu, int town, int zero_based, uint32_t *price)
{
    (void)town;
    if (!enabled || !price) return 0;
    if (!shields_menu && zero_based >= 32) {
        int i = zero_based - 32;
        if (i < 0 || i >= nspell) return 0;
        *price = (uint32_t)spells[i].price;
        return 1;
    }
    if (!shields_menu && zero_based >= 16 && zero_based < 32) {
        SwordDef *d = sword_by_id(zero_based - 16 + 7);
        if (!d) return 0;
        *price = (uint32_t)d->price;
        return 1;
    }
    if (shields_menu && zero_based >= 6) {
        ShieldDef *d = shield_by_id(zero_based - 6 + 7);
        if (!d) return 0;
        *price = (uint32_t)d->price;
        return 1;
    }
    return 0;
}

int extra_equip_price(int shields_menu, int town, int equip_id, uint32_t *price)
{
    (void)town;
    if (!enabled || !price || equip_id < 7) return 0;
    if (!shields_menu) {
        SwordDef *d = sword_by_id(equip_id);
        if (!d) return 0;
        *price = (uint32_t)d->price;
        return 1;
    }
    ShieldDef *d = shield_by_id(equip_id);
    if (!d) return 0;
    *price = (uint32_t)d->price;
    return 1;
}

/* ---------------------------------------------------------------- save side */

static int any_extra(const Game *g)
{
    if (g && g->sword > 6) return 1;
    if (g && g->shield > 6) return 1;
    if (g && g->magic_sel > 7) return 1;
    for (int id = 8; id <= 31; id++) if (sst[id].learned) return 1;
    return 0;
}

void extra_scrub_save(const Game *g, uint8_t page[256])
{
    if (!enabled || !g || !page) return;
    if (g->sword > 6) {
        int v = (vanilla_sword >= 1 && vanilla_sword <= 6) ? vanilla_sword : 1;
        page[0x92] = (uint8_t)v;
    }
    if (g->shield > 6) {
        page[0x93] = (uint8_t)((vanilla_shield >= 0 && vanilla_shield <= 6) ? vanilla_shield : 0);
        page[0x94] = (uint8_t)vanilla_shp;
        page[0x95] = (uint8_t)(vanilla_shp >> 8);
        page[0x96] = (uint8_t)vanilla_smax;
        page[0x97] = (uint8_t)(vanilla_smax >> 8);
    }
    if (g->magic_sel > 7) {
        int v = (vanilla_magic >= 0 && vanilla_magic <= 7) ? vanilla_magic : 0;
        page[0x9D] = (uint8_t)v;
    }
}

static int side_path(char *out, size_t n, const char *dir, const char *base)
{
    if (!out || !base || !base[0]) return 0;
    if (dir && dir[0]) snprintf(out, n, "%s/%s.usr.extra", dir, base);
    else snprintf(out, n, "%s.usr.extra", base);
    return 1;
}

int extra_save_side(const Game *g, const char *dir, const char *base)
{
    char path[1024];
    if (!side_path(path, sizeof path, dir, base)) return 0;
    if (!enabled || !any_extra(g)) { remove(path); return 0; }
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "# zeliard extra 1\n");
    if (g->sword > 6) fprintf(f, "sword=%u\nvanilla_sword=%d\n", g->sword, vanilla_sword);
    if (g->shield > 6) {
        fprintf(f, "shield=%u\nshield_hp=%u\n", g->shield, g->shield_hp);
        unsigned mx = (unsigned)(g->page[P_SHIELD_MAX] | (g->page[P_SHIELD_MAX + 1] << 8));
        fprintf(f, "shield_max=%u\nvanilla_shield=%d\nvanilla_shp=%u\nvanilla_smax=%u\n",
                mx, vanilla_shield, vanilla_shp, vanilla_smax);
    }
    if (g->magic_sel > 7) fprintf(f, "magic=%u\nvanilla_magic=%d\n", g->magic_sel, vanilla_magic);
    for (int id = 8; id <= 31; id++)
        if (sst[id].learned)
            fprintf(f, "spell=%d %u %u\n", id, sst[id].count, sst[id].maxc);
    int bad = ferror(f);
    if (fclose(f) || bad) return -1;
    return 0;
}

int extra_load_side(Game *g, const char *dir, const char *base)
{
    if (!enabled || !g) return 0;
    char path[1024];
    if (!side_path(path, sizeof path, dir, base)) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        char *s = trim(line);
        if (!*s || *s == '#') continue;
        if (!strncmp(s, "sword=", 6)) held_sword = atoi(s + 6);
        else if (!strncmp(s, "vanilla_sword=", 14)) vanilla_sword = atoi(s + 14);
        else if (!strncmp(s, "shield=", 7)) held_shield = atoi(s + 7);
        else if (!strncmp(s, "shield_hp=", 10)) g->shield_hp = (uint16_t)atoi(s + 10);
        else if (!strncmp(s, "shield_max=", 11)) {
            int mx = atoi(s + 11);
            g->page[P_SHIELD_MAX] = (uint8_t)mx;
            g->page[P_SHIELD_MAX + 1] = (uint8_t)(mx >> 8);
        }
        else if (!strncmp(s, "vanilla_shield=", 15)) vanilla_shield = atoi(s + 15);
        else if (!strncmp(s, "vanilla_shp=", 12)) vanilla_shp = (uint16_t)atoi(s + 12);
        else if (!strncmp(s, "vanilla_smax=", 13)) vanilla_smax = (uint16_t)atoi(s + 13);
        else if (!strncmp(s, "magic=", 6)) held_magic = atoi(s + 6);
        else if (!strncmp(s, "vanilla_magic=", 14)) vanilla_magic = atoi(s + 14);
        else if (!strncmp(s, "spell=", 6)) {
            int id = 0, cnt = 0, mx = 0;
            if (sscanf(s + 6, "%d %d %d", &id, &cnt, &mx) >= 2 && id >= 8 && id <= 31) {
                sst[id].learned = 1;
                sst[id].count = (uint8_t)(cnt < 0 ? 0 : cnt > 255 ? 255 : cnt);
                sst[id].maxc = (uint8_t)(mx < 0 ? 0 : mx > 255 ? 255 : mx);
            }
        }
    }
    fclose(f);
    if (held_sword > 6 && sword_by_id(held_sword)) {
        if (g->sword >= 1 && g->sword <= 6) vanilla_sword = g->sword;
        g->sword = (uint8_t)held_sword;
        g->page[0x92] = g->sword;
    }
    if (held_shield > 6 && shield_by_id(held_shield)) {
        g->shield = (uint8_t)held_shield;
        g->page[0x93] = g->shield;
        g->hud_panels |= 2;
    }
    if (held_magic > 7 && spell_by_id(held_magic)) {
        if (g->magic_sel >= 1 && g->magic_sel <= 7) vanilla_magic = g->magic_sel;
        g->magic_sel = (uint8_t)held_magic;
        g->page[0x9D] = g->magic_sel;
        g->hud_panels |= 1;
    }
    return 1;
}

void extra_note_icon(int category, int id, int x, int y, int w, int h)
{
    if (!enabled || id <= 0) return;
    hd_note(HD_EXTRA, category, id, x, y, w, h, NULL);
}
