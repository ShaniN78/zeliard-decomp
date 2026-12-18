/* monsters_ext.c — tactical archetypes, elemental statuses, remake difficulty.
 *
 * State lives here, not in Game, so the savestate blob and the headless
 * logic hash do not move while the three toggles are off.  See
 * docs/MONSTERS_ELEMENTAL.md.
 */
#include "monsters_ext.h"
#include "enemy.h"
#include "extra.h"
#include "hd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ST_WALK = 0, ST_TELE = 1, ST_DASH = 2 };

typedef struct Slot {
    uint8_t arch;
    uint8_t elite;
    uint8_t element;
    uint8_t assigned;
    uint8_t locked;
    uint8_t primed;
    uint8_t state;
    uint8_t timer;
    uint8_t dash;
    uint8_t burn, freeze, shock, poison;
    uint8_t hp_max;
} Slot;

typedef struct Cue {
    int x, y, life, kind, value, rgb;
} Cue;

static int monsters_on, status_on, remake_on;
static Slot slot[MAX_OBJS];
static Cue cues[24];
static int ncues;
static unsigned noted_src;
static int pending_elem;
static int hero_burn, hero_freeze, hero_shock, hero_poison;

static char best_path[1024];
static int best_bound;
static uint8_t best_weak[8][8];
static uint8_t best_resist[8][8];

static const uint8_t BOLT_TAG[6] = {0, 1, 2, 3, 4, 5};

/* ------------------------------------------------------------------ flags */

void monsters_ext_reset(void)
{
    monsters_on = status_on = remake_on = 0;
    memset(slot, 0, sizeof slot);
    memset(cues, 0, sizeof cues);
    ncues = 0;
    noted_src = 0;
    pending_elem = 0;
    hero_burn = hero_freeze = hero_shock = hero_poison = 0;
    best_bound = 0;
    best_path[0] = 0;
    memset(best_weak, 0, sizeof best_weak);
    memset(best_resist, 0, sizeof best_resist);
}

void monsters_ext_set_monsters(int on) { monsters_on = on != 0; }
void monsters_ext_set_status(int on)   { status_on = on != 0; }
void monsters_ext_set_remake(int on)   { remake_on = on != 0; }
int  monsters_ext_monsters_on(void)    { return monsters_on; }
int  monsters_ext_status_on(void)      { return status_on; }
int  monsters_ext_remake_on(void)      { return remake_on; }

static int any_on(void) { return monsters_on || status_on || remake_on; }

static int slot_index(const Game *g, const MapObj *o)
{
    if (!g || !o) return -1;
    int i = (int)(o - g->obj);
    if (i < 0 || i >= MAX_OBJS) return -1;
    return i;
}

/* --------------------------------------------------------------- elements */

static int element_bits(int elem)
{
    switch (elem) {
    case MX_ELEM_FIRE:      return 1;
    case MX_ELEM_ICE:       return 2;
    case MX_ELEM_LIGHTNING: return 4;
    case MX_ELEM_POISON:    return 8;
    case MX_ELEM_WATER:     return 2 | 16;   /* water also counts as ice */
    default:                return 0;
    }
}

static int hit_element(const Game *g, unsigned src)
{
    if (!g) return MX_ELEM_NONE;
    if (src == 1) {
        if (g->sword == 8) return MX_ELEM_LIGHTNING;   /* Tempest Sword */
        if (g->sword == 9) return MX_ELEM_FIRE;        /* Dawn Brand */
        return MX_ELEM_NONE;
    }
    /* magic source is spell id + 1 (shots.c 8C61): 3 Saeta, 4 Fuego, 6 Rascar, 7 Agua, 8 Guerra */
    if (src == 3 || src == 8) return MX_ELEM_LIGHTNING;
    if (src == 4) return MX_ELEM_FIRE;
    if (src == 6) return MX_ELEM_POISON;
    if (src == 7) return MX_ELEM_WATER;
    if (src == EXTRA_HIT_SRC || src >= 9) {
        int id = g->magic_sel;
        if (id == 8) return MX_ELEM_LIGHTNING;         /* Cadena */
        if (id == 9) return MX_ELEM_FIRE;              /* Orbe */
    }
    return MX_ELEM_NONE;
}

static int status_for_element(int elem)
{
    switch (elem) {
    case MX_ELEM_FIRE:      return MX_ST_BURN;
    case MX_ELEM_ICE:
    case MX_ELEM_WATER:     return MX_ST_FREEZE;
    case MX_ELEM_LIGHTNING: return MX_ST_SHOCK;
    case MX_ELEM_POISON:    return MX_ST_POISON;
    default:                return 0;
    }
}

/* Cavern chart.  Bits: fire 1, ice 2, lightning 4, poison 8, water 16. */
static void cavern_affinity(int cavern, int *weak, int *resist)
{
    *weak = 0;
    *resist = 0;
    switch (cavern) {
    case 1: *weak = 4; break;                              /* open cave, lightning */
    case 2: *weak = 1; break;                              /* plants and slimes, fire */
    case 3: *weak = 2; break;                              /* burrowers, ice */
    case 4: *weak = 1; *resist = 2 | 16; break;            /* ice cave */
    case 5: *weak = 4; *resist = 2 | 16; break;            /* water cave */
    case 6: *weak = 1; *resist = 8; break;                 /* ghosts */
    case 7: *weak = 2 | 16; *resist = 1; break;            /* heat cave */
    case 8: *weak = 4; break;                              /* armored depths */
    default: break;
    }
}

static void foe_affinity(const Game *g, const MapObj *o, int *weak, int *resist)
{
    int cav = (g && g->map) ? g->map->cavern : 0;
    cavern_affinity(cav, weak, resist);
    int i = slot_index(g, o);
    if (i >= 0 && slot[i].arch == MX_ARCH_SHIELD) *weak |= 4;
    if (i >= 0 && (slot[i].arch == MX_ARCH_SLIME || slot[i].arch == MX_ARCH_SPLIT)) *weak |= 1;
    int cls = o ? (o->type & 7) : 0;
    /* Armored originals: ice shell, charging beetle, late gunner. */
    if ((cav == 4 && cls == 0) || (cav == 3 && cls == 3) || (cav == 8 && cls == 3))
        *weak |= 4;
}

static int boss_affinity_weak(int index)
{
    switch (index) {
    case 1:  return 4;          /* crab, armored */
    case 3:  return 4;          /* tako, water, lightning */
    case 5:  return 1;          /* tori */
    case 7:  return 2 | 16;     /* zela, heat */
    case 9:  return 1;
    case 11: return 4;
    case 13: return 2 | 16;     /* dragon, fire */
    case 15: return 4;
    case 16: return 1;
    case 17: return 4;
    case 18: return 2 | 16;
    default: return 0;
    }
}

static int boss_affinity_resist(int index)
{
    switch (index) {
    case 3:  return 2 | 16;
    case 7:  return 1;
    case 13: return 1;
    case 18: return 1;
    default: return 0;
    }
}

/* -------------------------------------------------------------- bestiary */

static void best_load(void)
{
    if (!best_path[0]) return;
    FILE *f = fopen(best_path, "r");
    if (!f) return;
    char line[128];
    if (!fgets(line, sizeof line, f) || strncmp(line, "ZELBEST1", 8) != 0) {
        fclose(f);
        return;
    }
    while (fgets(line, sizeof line, f)) {
        unsigned cav, cls, w, r;
        if (sscanf(line, "d %u %u %u %u", &cav, &cls, &w, &r) == 4 &&
            cav >= 1 && cav <= 8 && cls < 8) {
            best_weak[cav - 1][cls] = (uint8_t)w;
            best_resist[cav - 1][cls] = (uint8_t)r;
        }
    }
    fclose(f);
}

static void best_save(void)
{
    if (!best_path[0]) return;
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", best_path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "ZELBEST1\n");
    fprintf(f, "# elemental bestiary — not a NAME.USR save\n");
    for (int c = 0; c < 8; c++)
        for (int k = 0; k < 8; k++)
            if (best_weak[c][k] || best_resist[c][k])
                fprintf(f, "d %d %d %u %u\n", c + 1, k, best_weak[c][k], best_resist[c][k]);
    if (fclose(f)) { remove(tmp); return; }
    if (rename(tmp, best_path)) remove(tmp);
}

void monsters_ext_bind_side(const char *ini_path)
{
    best_bound = 1;
    memset(best_weak, 0, sizeof best_weak);
    memset(best_resist, 0, sizeof best_resist);
    if (!ini_path || !ini_path[0]) {
        snprintf(best_path, sizeof best_path, "zeliard-bestiary.dat");
        best_load();
        return;
    }
    snprintf(best_path, sizeof best_path, "%s", ini_path);
    char *slash = strrchr(best_path, '/');
#ifdef _WIN32
    char *bslash = strrchr(best_path, '\\');
    if (bslash > slash) slash = bslash;
#endif
    if (!slash) {
        snprintf(best_path, sizeof best_path, "zeliard-bestiary.dat");
        best_load();
        return;
    }
    size_t used = (size_t)(slash + 1 - best_path);
    snprintf(slash + 1, sizeof best_path - used, "zeliard-bestiary.dat");
    best_load();
}

int monsters_ext_known(int cavern, int cls, int element, int weak)
{
    if (cavern < 1 || cavern > 8 || cls < 0 || cls > 7) return 0;
    int bit = element_bits(element);
    if (element == MX_ELEM_WATER) bit = 16;
    if (!bit) return 0;
    uint8_t m = weak ? best_weak[cavern - 1][cls] : best_resist[cavern - 1][cls];
    return (m & bit) != 0;
}

static void best_note(const Game *g, const MapObj *o, int elem, int was_weak)
{
    if (!status_on || !best_bound || !g || !g->map || !o) return;
    int cav = g->map->cavern;
    int cls = o->type & 7;
    if (cav < 1 || cav > 8) return;
    int bit = element_bits(elem);
    if (elem == MX_ELEM_WATER) bit = 16;
    if (!bit) return;
    uint8_t *m = was_weak ? &best_weak[cav - 1][cls] : &best_resist[cav - 1][cls];
    if (*m & bit) return;
    *m = (uint8_t)(*m | bit);
    best_save();
}

/* ------------------------------------------------------------------- roles */

static uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static int immune_class(const Game *g, const MapObj *o)
{
    if (!g || !g->map || !o) return 1;
    int cav = g->map->cavern;
    int cls = o->type & 7;
    if (o->type & 0x18) return 1;                 /* dying or item */
    if ((o->col >> 8) == 0xFF) return 1;
    if (cav == 4 && (cls == 2 || cls == 3)) return 1;   /* icicles */
    if (cav == 6 && cls == 4) return 1;                 /* falling rock */
    return 0;
}

int monsters_ext_roll(const Game *g, int index, int *arch, int *elite)
{
    int a = MX_ARCH_NONE, e = 0;
    if (arch) *arch = a;
    if (elite) *elite = e;
    if (!monsters_on || !g || index < 0 || index >= MAX_OBJS) return 0;
    const MapObj *o = &g->obj[index];
    if (immune_class(g, o)) return 0;
    /* The lower half of a tall sprite is not its own creature. */
    if ((o->type & 1) && index > 0 && (g->obj[index - 1].flags & 0x10)) return 0;
    uint32_t h = mix32((uint32_t)(g->map ? g->map->cavern : 1) * 131u
                       + (uint32_t)(o->type & 7) * 17u
                       + (uint32_t)o->home_col * 3u
                       + o->home_row
                       + (uint32_t)index * 97u);
    int rate = remake_on ? 28 : 12;
    e = ((h % 100u) < (uint32_t)rate);
    switch ((h >> 8) % 20u) {
    case 8: case 9: case 10: a = MX_ARCH_SHIELD; break;
    case 11: case 12: case 13: a = MX_ARCH_CASTER; break;
    case 14: case 15: case 16: a = MX_ARCH_CHARGER; break;
    case 17: case 18: case 19: a = MX_ARCH_SLIME; break;
    default: a = MX_ARCH_NONE; break;
    }
    /* A tall body cannot run the single-sprite mover.  It can still guard. */
    if ((o->flags & 0x10) && a != MX_ARCH_NONE && a != MX_ARCH_SHIELD)
        a = MX_ARCH_SHIELD;
    if (arch) *arch = a;
    if (elite) *elite = e;
    return 1;
}

static void assign_slot(Game *g, int index)
{
    if (!monsters_on || index < 0 || index >= MAX_OBJS) return;
    if (slot[index].locked || slot[index].assigned) return;
    int arch = 0, elite = 0;
    monsters_ext_roll(g, index, &arch, &elite);
    slot[index].arch = (uint8_t)arch;
    slot[index].elite = (uint8_t)elite;
    slot[index].assigned = 1;
    int cav = (g && g->map) ? g->map->cavern : 1;
    static const uint8_t theme[9] = {
        0, MX_ELEM_LIGHTNING, MX_ELEM_FIRE, MX_ELEM_ICE, MX_ELEM_ICE,
        MX_ELEM_WATER, MX_ELEM_POISON, MX_ELEM_FIRE, MX_ELEM_LIGHTNING
    };
    slot[index].element = cav >= 1 && cav <= 8 ? theme[cav] : MX_ELEM_NONE;
}

void monsters_ext_on_load(Game *g)
{
    (void)g;
    memset(slot, 0, sizeof slot);
    ncues = 0;
}

void monsters_ext_on_spawn(Game *g, MapObj *o)
{
    int i = slot_index(g, o);
    if (i < 0) return;
    if (!monsters_on) { memset(&slot[i], 0, sizeof slot[i]); return; }
    memset(&slot[i], 0, sizeof slot[i]);
    assign_slot(g, i);
}

void monsters_ext_set_role(int index, int arch, int elite, int element)
{
    if (index < 0 || index >= MAX_OBJS) return;
    memset(&slot[index], 0, sizeof slot[index]);
    slot[index].arch = (uint8_t)arch;
    slot[index].elite = elite ? 1 : 0;
    slot[index].element = (uint8_t)element;
    slot[index].assigned = 1;
    slot[index].locked = 1;
    /* A plain elite is primed by after_ai, which is what scales its HP.
     * A mover archetype is ready on the next frame. */
    slot[index].primed = arch != MX_ARCH_NONE;
    slot[index].hp_max = 0;
}

void monsters_ext_set_status_timer(int index, int status, int frames)
{
    if (index < 0 || index >= MAX_OBJS) return;
    if (frames < 0) frames = 0;
    if (frames > 255) frames = 255;
    if (status == MX_ST_BURN) slot[index].burn = (uint8_t)frames;
    else if (status == MX_ST_FREEZE) slot[index].freeze = (uint8_t)frames;
    else if (status == MX_ST_SHOCK) slot[index].shock = (uint8_t)frames;
    else if (status == MX_ST_POISON) slot[index].poison = (uint8_t)frames;
}

int monsters_ext_status_timer(int index, int status)
{
    if (index < 0 || index >= MAX_OBJS) return 0;
    if (status == MX_ST_BURN) return slot[index].burn;
    if (status == MX_ST_FREEZE) return slot[index].freeze;
    if (status == MX_ST_SHOCK) return slot[index].shock;
    if (status == MX_ST_POISON) return slot[index].poison;
    return 0;
}

int monsters_ext_state(int index)
{
    if (index < 0 || index >= MAX_OBJS) return 0;
    return slot[index].state;
}

int monsters_ext_elite_rate(void) { return remake_on ? 28 : 12; }

/* -------------------------------------------------------------------- cues */

static void push_cue(int x, int y, int kind, int value, int rgb)
{
    if (!any_on()) return;
    if (ncues >= 24) {
        memmove(cues, cues + 1, sizeof(Cue) * 23);
        ncues = 23;
    }
    Cue *c = &cues[ncues++];
    c->x = x;
    c->y = y;
    c->life = 14;
    c->kind = kind;
    c->value = value;
    c->rgb = rgb;
}

static int foe_px(const Game *g, const MapObj *o, int *x, int *y)
{
    if (!g || !o || o->rcol == 0xFF) return 0;
    int e = g->wide;
    int sc = (int)o->rcol - (4 + e);
    int sr = (int)((o->row - g->scroll_row) & 0x3F);
    if (sr > 40) sr -= 64;
    if (x) *x = 48 + sc * 8;
    if (y) *y = 14 + sr * 8;
    return 1;
}

void monsters_ext_clink(Game *g, const MapObj *o)
{
    int x = 0, y = 0;
    if (!foe_px(g, o, &x, &y)) return;
    push_cue(x + 8, y, 1, 0, 0xE8E4DC);
}

static void push_damage_cue(const Game *g, const MapObj *o, unsigned dealt, int elem)
{
    int x = 0, y = 0;
    if (!foe_px(g, o, &x, &y)) return;
    int rgb = 0xF0F0F0;
    if (elem == MX_ELEM_FIRE) rgb = 0xFF5020;
    else if (elem == MX_ELEM_ICE || elem == MX_ELEM_WATER) rgb = 0x8CD2FF;
    else if (elem == MX_ELEM_LIGHTNING) rgb = 0xFFF050;
    else if (elem == MX_ELEM_POISON) rgb = 0x78DC3C;
    push_cue(x + 4, y - 2, 0, (int)dealt, rgb);
}

/* -------------------------------------------------------------- archetype */

static int tele_frames(void) { return remake_on ? 3 : 6; }
static int caster_period(void) { return remake_on ? 18 : 32; }
static int charger_windup(void) { return remake_on ? 12 : 20; }
static int dash_cells(void) { return remake_on ? 10 : 7; }

static void fire_bolt(Game *g, MapObj *o, int element, int damage)
{
    if (!g || !o || o->rcol == 0 || o->rcol == 0xFF) return;
    int body = hero_rcol(g);
    int dir = (body >= (int)o->rcol) ? 0 : 4;
    Shot s;
    memset(&s, 0, sizeof s);
    s.col = o->rcol;
    s.row = o->row;
    s.cell = 0x0E;
    s.life = (uint8_t)(remake_on ? 16 : 12);
    s.flags = (uint8_t)dir;
    s.damage = (uint8_t)(damage < 1 ? 1 : damage > 255 ? 255 : damage);
    s.script = (const uint8_t *)monsters_ext_bolt_tag(element);
    shot_spawn(g, &s);
    int x = 0, y = 0;
    if (foe_px(g, o, &x, &y)) push_cue(x + (dir ? 0 : 16), y + 4, 2, element, 0);
}

static void ai_caster(Game *g, MapObj *o, Slot *s)
{
    if (!ai_step(g, o, 6)) return;
    int body = hero_rcol(g);
    int dx = (int)o->rcol - body;
    if (dx < 0) dx = -dx;
    int toward = (body >= (int)o->rcol) ? 0 : 4;
    int away = toward ^ 4;
    if (s->state == ST_TELE) {
        if (++s->timer >= tele_frames()) {
            int dmg = remake_on ? 10 : 6;
            fire_bolt(g, o, s->element ? s->element : MX_ELEM_FIRE, dmg);
            s->state = ST_WALK;
            s->timer = 0;
        }
        return;
    }
    if (g->frame_no > 0 && (g->frame_no % (unsigned)caster_period()) == 0 && dx > 2 && dx < 16) {
        s->state = ST_TELE;
        s->timer = 0;
        return;
    }
    if ((g->frame_no & 1) == 0) {
        if (dx < 5) ai_step(g, o, away);
        else if (dx > 9) ai_step(g, o, toward);
    }
}

static void ai_charger(Game *g, MapObj *o, Slot *s)
{
    if (!ai_step(g, o, 6)) return;
    int faces_right = (o->hit & FACING_RIGHT) != 0;
    if (s->state == ST_TELE) {
        if (++s->timer >= tele_frames()) {
            s->state = ST_DASH;
            s->timer = 0;
            s->dash = (uint8_t)dash_cells();
        }
        return;
    }
    if (s->state == ST_DASH) {
        int dir = faces_right ? 0 : 4;
        if (ai_step(g, o, dir) || s->dash == 0 || --s->dash == 0) {
            s->state = ST_WALK;
            s->timer = 0;
        }
        return;
    }
    if (++s->timer >= charger_windup()) {
        int body = hero_rcol(g);
        if (body >= (int)o->rcol) o->hit = (uint8_t)(o->hit | FACING_RIGHT);
        else o->hit = (uint8_t)(o->hit & (uint8_t)~FACING_RIGHT);
        s->state = ST_TELE;
        s->timer = 0;
        return;
    }
    if ((s->timer & 1) == 0) {
        int body = hero_rcol(g);
        int dir = (body >= (int)o->rcol) ? 0 : 4;
        if (dir == 0) o->hit = (uint8_t)(o->hit | FACING_RIGHT);
        else o->hit = (uint8_t)(o->hit & (uint8_t)~FACING_RIGHT);
        ai_step(g, o, dir);
    }
}

static void ai_split(Game *g, MapObj *o, Slot *s)
{
    (void)s;
    if (!ai_step(g, o, 6)) return;
    int body = hero_rcol(g);
    int dir = (body >= (int)o->rcol) ? 0 : 4;
    if (dir == 0) o->hit = (uint8_t)(o->hit | FACING_RIGHT);
    else o->hit = (uint8_t)(o->hit & (uint8_t)~FACING_RIGHT);
    ai_step(g, o, dir);                 /* every frame: faster than the parent */
}

static int dot_tick(Game *g, MapObj *o, Slot *s)
{
    if (!status_on) return 0;
    int killed = 0;
    if (s->burn) {
        s->burn--;
        if (s->burn && (s->burn % 8) == 0) {
            unsigned d = 2;
            if (o->hp > d) {
                o->hp = (uint8_t)(o->hp - d);
                push_damage_cue(g, o, d, MX_ELEM_FIRE);
            } else killed = 1;
        }
    }
    if (!killed && s->poison) {
        s->poison--;
        if (s->poison && (s->poison % 12) == 0) {
            unsigned d = 1;
            if (o->hp > d) {
                o->hp = (uint8_t)(o->hp - d);
                push_damage_cue(g, o, d, MX_ELEM_POISON);
            } else killed = 1;
        }
    }
    if (killed) {
        o->hp = 0;
        kill_with_exp(g, o);
        return 1;
    }
    return 0;
}

int monsters_ext_before_ai(Game *g, MapObj *o)
{
    if (!any_on()) return 0;
    int i = slot_index(g, o);
    if (i < 0) return 0;
    if ((o->col >> 8) == 0xFF) return 0;
    if (o->type & 0x18) return 0;
    if (monsters_on) assign_slot(g, i);
    /* A landed hit still belongs to the original damage path. */
    if (o->hit & 0x20) return 0;
    Slot *s = &slot[i];
    if (dot_tick(g, o, s)) return 1;
    if (o->type & 0x18) return 1;
    if (status_on && s->shock) {
        s->shock--;
        return 1;
    }
    if (status_on && s->freeze) {
        int skip = s->freeze & 1;
        s->freeze--;
        if (skip) {
            ai_step(g, o, 6);
            return 1;
        }
    }
    if (monsters_on && s->primed) {
        if (s->arch == MX_ARCH_CASTER) { ai_caster(g, o, s); return 1; }
        if (s->arch == MX_ARCH_CHARGER) { ai_charger(g, o, s); return 1; }
        if (s->arch == MX_ARCH_SPLIT) { ai_split(g, o, s); return 1; }
    }
    return 0;
}

void monsters_ext_after_ai(Game *g, MapObj *o)
{
    if (!any_on()) return;
    int i = slot_index(g, o);
    if (i < 0) return;
    if ((o->col >> 8) == 0xFF || (o->type & 0x18)) return;
    Slot *s = &slot[i];
    if ((monsters_on || remake_on) && !s->primed && o->hp) {
        s->primed = 1;
        if (!s->hp_max) s->hp_max = o->hp;
        if (monsters_on && s->elite) {
            int mul = remake_on ? 3 : 2;
            int hp = (int)o->hp * mul;
            if (hp > 255) hp = 255;
            if (hp < 1) hp = 1;
            o->hp = (uint8_t)hp;
            s->hp_max = o->hp;
        }
    }
    if (!remake_on || s->arch != MX_ARCH_NONE || !s->primed) return;
    if (s->shock || s->freeze) return;
    if (o->flags & 0x10) return;
    if ((g->frame_no % 3u) != 0) return;
    if (!ai_step(g, o, 6)) return;            /* still falling */
    int body = hero_rcol(g);
    int dx = (int)o->rcol - body;
    if (dx < 0) dx = -dx;
    if (dx == 0 || dx > 10) return;
    int dir = (body >= (int)o->rcol) ? 0 : 4;
    ai_step(g, o, dir);
}

/* ------------------------------------------------------------------- hero */

static void apply_hero_status(int status, int frames)
{
    if (!status_on || frames <= 0) return;
    if (status == MX_ST_BURN && hero_burn < frames) hero_burn = frames;
    else if (status == MX_ST_FREEZE && hero_freeze < frames) hero_freeze = frames;
    else if (status == MX_ST_SHOCK && hero_shock < frames) hero_shock = frames;
    else if (status == MX_ST_POISON && hero_poison < frames) hero_poison = frames;
}

void monsters_ext_set_hero_status(int status, int frames)
{
    if (frames < 0) frames = 0;
    if (frames > 255) frames = 255;
    if (status == MX_ST_BURN) hero_burn = frames;
    else if (status == MX_ST_FREEZE) hero_freeze = frames;
    else if (status == MX_ST_SHOCK) hero_shock = frames;
    else if (status == MX_ST_POISON) hero_poison = frames;
}

int monsters_ext_hero_status(int status)
{
    if (status == MX_ST_BURN) return hero_burn;
    if (status == MX_ST_FREEZE) return hero_freeze;
    if (status == MX_ST_SHOCK) return hero_shock;
    if (status == MX_ST_POISON) return hero_poison;
    return 0;
}

static void clear_hero_poison(void) { hero_poison = 0; }
static void clear_hero_all(void) { hero_burn = hero_freeze = hero_shock = hero_poison = 0; }

void monsters_ext_on_potion(Game *g, int potion_id)
{
    (void)g;
    if (!status_on) return;
    /* Ken'ko Potion and Juu-en Potion are the antidote draughts. */
    if (potion_id == 0 || potion_id == 1) clear_hero_poison();
}

void monsters_ext_on_heal(Game *g)
{
    (void)g;
    if (!status_on) return;
    clear_hero_all();
}

int monsters_ext_hero_halt(const Game *g)
{
    if (!status_on || !g) return 0;
    if (hero_shock) return 1;
    if (hero_freeze && (g->frame_no & 1)) return 1;
    return 0;
}

const void *monsters_ext_bolt_tag(int element)
{
    if (element < 1 || element > 5) return NULL;
    return &BOLT_TAG[element];
}

void monsters_ext_arm_bolt(const void *script)
{
    pending_elem = 0;
    if (!status_on || !script) return;
    const uint8_t *p = (const uint8_t *)script;
    if (p >= &BOLT_TAG[1] && p <= &BOLT_TAG[5]) pending_elem = (int)(p - BOLT_TAG);
}

unsigned monsters_ext_hero_incoming(Game *g, unsigned dmg)
{
    int elem = pending_elem;
    pending_elem = 0;
    if (!status_on || !g) return dmg;
    if (hero_shock && dmg) {
        dmg = dmg * 3 / 2;
        if (dmg > 65535) dmg = 65535;
    }
    if (elem) apply_hero_status(status_for_element(elem),
                                elem == MX_ELEM_LIGHTNING ? 8 :
                                elem == MX_ELEM_POISON ? 80 :
                                elem == MX_ELEM_FIRE ? 40 : 48);
    return dmg;
}

void monsters_ext_frame(Game *g)
{
    if (!any_on() || !g) return;
    for (int i = 0; i < ncues; ) {
        if (--cues[i].life <= 0) {
            cues[i] = cues[ncues - 1];
            ncues--;
        } else {
            cues[i].y--;
            i++;
        }
    }
    if (!status_on) return;
    if (hero_burn) {
        hero_burn--;
        if (hero_burn && (hero_burn % 10) == 0) hero_damage(g, 2);
    }
    if (hero_poison) {
        hero_poison--;
        if (hero_poison && (hero_poison % 12) == 0) hero_damage(g, 2);
    }
    if (hero_freeze) hero_freeze--;
    if (hero_shock) hero_shock--;
}

/* ------------------------------------------------------------------ combat */

int monsters_ext_sword_blocked(const Game *g, const MapObj *o)
{
    if (!monsters_on || !g || !o) return 0;
    if (g->attack_type != 0) return 0;
    int i = slot_index(g, o);
    if (i < 0 || slot[i].arch != MX_ARCH_SHIELD) return 0;
    if (o->rcol == 0xFF) return 0;
    int body = hero_rcol(g);
    int delta = (int)o->rcol - body;
    int faces_right = (o->hit & FACING_RIGHT) != 0;
    if (delta == 0) {
        int hero_left = (g->hero_flags & FACE_LEFT) != 0;
        return faces_right == hero_left;
    }
    return faces_right ? delta < 0 : delta > 0;
}

void monsters_ext_note_source(unsigned src)
{
    if (!status_on && !remake_on) return;
    noted_src = src;
}

unsigned monsters_ext_adjust_damage(Game *g, MapObj *o, unsigned src, unsigned raw)
{
    if (!status_on || !g || !o) return raw;
    int elem = hit_element(g, src);
    int weak = 0, resist = 0;
    foe_affinity(g, o, &weak, &resist);
    int bits = element_bits(elem);
    unsigned d = raw;
    int was_weak = 0, was_resist = 0;
    if (bits && (bits & weak)) { d *= 2; was_weak = 1; }
    else if (bits && (bits & resist)) { d /= 2; was_resist = 1; }
    int i = slot_index(g, o);
    if (i >= 0 && slot[i].shock && d) d = d * 3 / 2;
    if (d > 255) d = 255;
    if (was_weak || was_resist) best_note(g, o, elem, was_weak);
    return d;
}

static void apply_foe_status(Slot *s, int status)
{
    int frames = status == MX_ST_SHOCK ? 10 : status == MX_ST_POISON ? 80 :
                 status == MX_ST_BURN ? 40 : 48;
    if (status == MX_ST_BURN && s->burn < frames) s->burn = (uint8_t)frames;
    else if (status == MX_ST_FREEZE && s->freeze < frames) s->freeze = (uint8_t)frames;
    else if (status == MX_ST_SHOCK && s->shock < frames) s->shock = (uint8_t)frames;
    else if (status == MX_ST_POISON && s->poison < frames) s->poison = (uint8_t)frames;
}

void monsters_ext_on_hit(Game *g, MapObj *o, unsigned src, unsigned dealt)
{
    if (!status_on || !g || !o) return;
    int i = slot_index(g, o);
    if (i < 0) return;
    int elem = hit_element(g, src);
    int st = status_for_element(elem);
    if (st) apply_foe_status(&slot[i], st);
    if (dealt) push_damage_cue(g, o, dealt, elem);
}

static void spawn_child(Game *g, const MapObj *parent, const Slot *ps, int dc)
{
    int si = ai_find_spare(g);
    if (si < 0 || !g->map || g->map->width <= 0) return;
    int col = (int)parent->col + dc;
    int w = g->map->width;
    while (col < 0) col += w;
    while (col >= w) col -= w;
    uint8_t rc;
    if (ai_map_col_to_ring(g, (uint16_t)col, &rc)) return;
    if (rc == 0) return;
    int p = game_ring_index(g, parent->row, rc);
    if (g->ring[p] & 0x80) return;
    MapObj *c = &g->obj[si];
    memset(c, 0, sizeof *c);
    c->col = (uint16_t)col;
    c->row = parent->row;
    c->rcol = rc;
    c->type = (uint8_t)(parent->type & 0x0F);
    c->hit = (uint8_t)(parent->hit & FACING_RIGHT);
    {
        int hp = ps->hp_max ? (int)ps->hp_max / 2 : 2;
        if (hp < 1) hp = 1;
        if (hp > 255) hp = 255;
        c->hp = (uint8_t)hp;
    }
    c->home_col = c->col;
    c->home_row = c->row;
    c->home_type = c->type;
    c->phase = 1;
    memset(&slot[si], 0, sizeof slot[si]);
    slot[si].arch = MX_ARCH_SPLIT;
    slot[si].element = ps->element;
    slot[si].assigned = 1;
    slot[si].locked = 1;
    slot[si].primed = 1;
    slot[si].hp_max = c->hp;
}

void monsters_ext_on_death(Game *g, MapObj *o)
{
    if (!monsters_on || !g || !o) return;
    int i = slot_index(g, o);
    if (i < 0) return;
    Slot saved = slot[i];
    if (!(o->type & 0x18) && saved.arch == MX_ARCH_SLIME) {
        spawn_child(g, o, &saved, -2);
        spawn_child(g, o, &saved, 2);
    }
    if (saved.elite && !(o->type & 0x10)) {
        unsigned bonus = (unsigned)(20 + (o->type & 7) * 5);
        unsigned gold = 15, almas = 10;
        if (remake_on) { bonus *= 2; gold *= 2; almas *= 2; }
        exp_add(g, bonus);
        gold_add(g, gold);
        almas_add(g, almas);
    }
    memset(&slot[i], 0, sizeof slot[i]);
}

static int elite_touching(const Game *g)
{
    if (!monsters_on || !g) return 0;
    int body = hero_rcol(g);
    int hr = (g->hero_scr_row + g->scroll_row) & 63;
    int n = g->nobj < MAX_OBJS ? g->nobj : MAX_OBJS;
    for (int i = 0; i < n; i++) {
        if (!slot[i].elite) continue;
        const MapObj *o = &g->obj[i];
        if ((o->col >> 8) == 0xFF || o->rcol == 0xFF) continue;
        if (o->type & 0x50) continue;
        int dc = (int)o->rcol - body;
        if (dc < -2 || dc > 2) continue;
        int dr = (int)((o->row - hr) & 63);
        if (dr > 32) dr -= 64;
        if (dr >= -2 && dr <= 2) return 1;
    }
    return 0;
}

unsigned monsters_ext_scale_contact(const Game *g, unsigned dmg)
{
    if (!dmg || !g) return dmg;
    if (!remake_on && !monsters_on) return dmg;
    unsigned m = dmg;
    if (remake_on) {
        m = m * 3 / 2;
        if (g->boss_map && g->boss.active && g->boss.hp0) {
            int ph = monsters_ext_boss_phase(g);
            if (ph >= 2) m = m * 3 / 2;
            if (ph >= 3) m = m * 3 / 2;
        }
    }
    if (elite_touching(g)) m *= 2;
    if (m > 65535) m = 65535;
    return m;
}

/* ------------------------------------------------------------------- bosses */

int monsters_ext_boss_phase(const Game *g)
{
    if (!remake_on || !g || !g->boss.hp0) return 1;
    if ((unsigned)g->boss.hp * 4u < g->boss.hp0) return 3;
    if ((unsigned)g->boss.hp * 2u < g->boss.hp0) return 2;
    return 1;
}

void monsters_ext_on_boss_init(Game *g)
{
    if (!remake_on || !g || !g->boss.active) return;
    unsigned hp = (unsigned)g->boss.hp0 * 3u / 2u;
    if (hp < g->boss.hp0) hp = g->boss.hp0;
    if (hp > 65535u) hp = 65535u;
    g->boss.hp0 = (uint16_t)hp;
    g->boss.hp = (uint16_t)hp;
}

void monsters_ext_boss_tick(Game *g)
{
    if (!remake_on || !g || !g->boss.active) return;
    if (g->boss_dying || g->boss_cutscene || g->boss_defeated) return;
    int ph = monsters_ext_boss_phase(g);
    int cadence = ph >= 3 ? 28 : ph >= 2 ? 48 : 80;
    if (g->frame_no == 0 || (g->frame_no % (unsigned)cadence) != 0) return;
    uint8_t rc;
    if (ai_map_col_to_ring(g, g->boss.col, &rc) || rc == 0) return;
    MapObj fake;
    memset(&fake, 0, sizeof fake);
    fake.col = g->boss.col;
    fake.row = g->boss.row;
    fake.rcol = rc;
    int elem = MX_ELEM_FIRE;
    int weak = boss_affinity_weak(g->boss.index);
    if (weak & 4) elem = MX_ELEM_LIGHTNING;
    else if (weak & (2 | 16)) elem = MX_ELEM_ICE;
    else if (weak & 8) elem = MX_ELEM_POISON;
    fire_bolt(g, &fake, elem, ph >= 3 ? 14 : ph >= 2 ? 10 : 6);
}

unsigned monsters_ext_boss_damage(Game *g, unsigned d)
{
    if (!status_on || !g || !d) return d;
    int elem = hit_element(g, noted_src);
    int bits = element_bits(elem);
    if (!bits) return d;
    int weak = boss_affinity_weak(g->boss.index);
    int resist = boss_affinity_resist(g->boss.index);
    if (bits & weak) d *= 2;
    else if (bits & resist) d /= 2;
    if (d > 65535) d = 65535;
    return d;
}

/* -------------------------------------------------------------- pictures */

void monsters_ext_note_sprite(const Game *g, const MapObj *o, int x, int y)
{
    if (!monsters_on || !g || !o) return;
    int i = slot_index(g, o);
    if (i < 0) return;
    if (slot[i].arch >= MX_ARCH_SHIELD && slot[i].arch <= MX_ARCH_SPLIT)
        hd_note(HD_EXTRA, MX_HD_ARCH, slot[i].arch, x, y, 16, 16, NULL);
    if (slot[i].elite)
        hd_note(HD_EXTRA, MX_HD_ELITE, 0, x, y, 16, 16, NULL);
}

static uint8_t *paint_buf;
static size_t paint_cap;

static void put_px(uint8_t *px, int w, int h, int scale,
                   int x, int y, int r, int g, int b,
                   int cx, int cy, int cw, int ch)
{
    if (x < cx || y < cy || x >= cx + cw || y >= cy + ch) return;
    if (scale < 1) scale = 1;
    for (int dy = 0; dy < scale; dy++) {
        int yy = y * scale + dy;
        if (yy < 0 || yy >= h) continue;
        for (int dx = 0; dx < scale; dx++) {
            int xx = x * scale + dx;
            if (xx < 0 || xx >= w) continue;
            uint8_t *p = px + ((size_t)yy * (size_t)w + (size_t)xx) * 3;
            p[0] = (uint8_t)r;
            p[1] = (uint8_t)g;
            p[2] = (uint8_t)b;
        }
    }
}

static void arch_rgb(int arch, int element, int *r, int *g, int *b)
{
    *r = 220; *g = 220; *b = 230;
    if (arch == MX_ARCH_SHIELD) { *r = 170; *g = 190; *b = 220; }
    else if (arch == MX_ARCH_CASTER) { *r = 190; *g = 120; *b = 255; }
    else if (arch == MX_ARCH_CHARGER) { *r = 255; *g = 150; *b = 60; }
    else if (arch == MX_ARCH_SLIME || arch == MX_ARCH_SPLIT) { *r = 80; *g = 220; *b = 90; }
    if (element == MX_ELEM_FIRE) { *r = 255; *g = 90; *b = 40; }
    else if (element == MX_ELEM_ICE || element == MX_ELEM_WATER) { *r = 140; *g = 210; *b = 255; }
    else if (element == MX_ELEM_LIGHTNING) { *r = 255; *g = 230; *b = 70; }
    else if (element == MX_ELEM_POISON) { *r = 110; *g = 210; *b = 50; }
}

/* 3x5 digits, bit 2 is the left pixel. */
static const uint8_t DIGIT[10][5] = {
    {0x7,0x5,0x5,0x5,0x7}, {0x2,0x6,0x2,0x2,0x7}, {0x7,0x1,0x7,0x4,0x7},
    {0x7,0x1,0x7,0x1,0x7}, {0x5,0x5,0x7,0x1,0x1}, {0x7,0x4,0x7,0x1,0x7},
    {0x7,0x4,0x7,0x5,0x7}, {0x7,0x1,0x2,0x2,0x2}, {0x7,0x5,0x7,0x5,0x7},
    {0x7,0x5,0x7,0x1,0x7},
};

static void draw_num(uint8_t *px, int w, int h, int scale, int x, int y, int value,
                     int r, int g, int b, int cx, int cy, int cw, int ch)
{
    if (value < 0) value = 0;
    if (value > 999) value = 999;
    char buf[4];
    int n = 0;
    if (value >= 100) buf[n++] = (char)('0' + value / 100);
    if (value >= 10) buf[n++] = (char)('0' + (value / 10) % 10);
    buf[n++] = (char)('0' + value % 10);
    for (int i = 0; i < n; i++) {
        const uint8_t *rows = DIGIT[buf[i] - '0'];
        for (int ry = 0; ry < 5; ry++)
            for (int rx = 0; rx < 3; rx++)
                if (rows[ry] & (4 >> rx))
                    put_px(px, w, h, scale, x + i * 4 + rx, y + ry, r, g, b, cx, cy, cw, ch);
    }
}

const uint8_t *monsters_ext_paint(const uint8_t *rgb, int w, int h, int scale,
                                  const Game *g, int clip_x, int clip_y,
                                  int clip_w, int clip_h)
{
    if (!any_on() || !rgb || !g || w < 1 || h < 1) return rgb;
    if (scale < 1) scale = 1;
    int src_w = (w % scale == 0) ? w / scale : w;
    int src_h = (h % scale == 0) ? h / scale : h;
    if (clip_w <= 0 || clip_h <= 0) {
        clip_x = 48; clip_y = 14;
        clip_w = src_w > 96 ? src_w - 96 : src_w;
        clip_h = src_h > 18 ? src_h - 18 : src_h;
    }
    int need = 0;
    if (ncues) need = 1;
    if (status_on && (hero_burn || hero_freeze || hero_shock || hero_poison)) need = 1;
    int n = g->nobj < MAX_OBJS ? g->nobj : MAX_OBJS;
    for (int i = 0; !need && i < n; i++) {
        if (slot[i].arch || slot[i].elite || slot[i].burn || slot[i].freeze ||
            slot[i].shock || slot[i].poison) need = 1;
    }
    if (!need) return rgb;
    size_t bytes = (size_t)w * (size_t)h * 3u;
    if (bytes / 3u != (size_t)w * (size_t)h) return rgb;
    if (paint_cap < bytes) {
        uint8_t *p = (uint8_t *)realloc(paint_buf, bytes);
        if (!p) return rgb;
        paint_buf = p;
        paint_cap = bytes;
    }
    memcpy(paint_buf, rgb, bytes);
    int lo = 0;
    if (src_w > 320 && src_w < 640) lo = (src_w - 320) / 16;

    for (int i = 0; i < n; i++) {
        const MapObj *o = &g->obj[i];
        const Slot *s = &slot[i];
        if (!s->arch && !s->elite && !s->burn && !s->freeze && !s->shock && !s->poison)
            continue;
        if ((o->col >> 8) == 0xFF || o->rcol == 0xFF) continue;
        if (o->type & 0x10) continue;
        int e = g->wide;
        int sc = (int)o->rcol - (4 + e);
        int sr = (int)((o->row - g->scroll_row) & 0x3F);
        if (sr > 40) sr -= 64;
        int x = 48 + (sc + lo) * 8;
        int y = 14 + sr * 8;
        int r, gc, b;
        arch_rgb(s->arch, s->element, &r, &gc, &b);
        if (s->freeze) { r = 160; gc = 220; b = 255; }
        else if (s->burn) { r = 255; gc = 70; b = 30; }
        else if (s->poison) { r = 90; gc = 200; b = 50; }
        else if (s->shock) { r = 255; gc = 240; b = 80; }
        if (s->arch || s->elite || s->freeze || s->burn || s->poison || s->shock) {
            for (int k = 0; k < 16; k++) {
                put_px(paint_buf, w, h, scale, x + k, y, r, gc, b, clip_x, clip_y, clip_w, clip_h);
                put_px(paint_buf, w, h, scale, x + k, y + 15, r, gc, b, clip_x, clip_y, clip_w, clip_h);
                put_px(paint_buf, w, h, scale, x, y + k, r, gc, b, clip_x, clip_y, clip_w, clip_h);
                put_px(paint_buf, w, h, scale, x + 15, y + k, r, gc, b, clip_x, clip_y, clip_w, clip_h);
            }
        }
        if (s->elite) {
            int pulse = (g->frame_no & 4) ? 255 : 190;
            for (int k = -1; k <= 16; k += 2) {
                put_px(paint_buf, w, h, scale, x + k, y - 2, pulse, pulse - 40, 40,
                       clip_x, clip_y, clip_w, clip_h);
                put_px(paint_buf, w, h, scale, x + k, y + 17, pulse, pulse - 40, 40,
                       clip_x, clip_y, clip_w, clip_h);
            }
            /* badge */
            for (int by = 0; by < 3; by++)
                for (int bx = 0; bx < 3; bx++)
                    put_px(paint_buf, w, h, scale, x + 13 + bx, y - 4 + by, 255, 210, 40,
                           clip_x, clip_y, clip_w, clip_h);
            if (s->hp_max) {
                int filled = (int)o->hp * 10 / (int)s->hp_max;
                if (filled < 0) filled = 0;
                if (filled > 10) filled = 10;
                for (int bx = 0; bx < 10; bx++) {
                    int br = bx < filled ? 80 : 40;
                    int bgc = bx < filled ? 220 : 40;
                    int bb = 40;
                    put_px(paint_buf, w, h, scale, x + 3 + bx, y - 3, br, bgc, bb,
                           clip_x, clip_y, clip_w, clip_h);
                }
            }
        }
        if (s->state == ST_TELE) {
            for (int k = 2; k < 14; k += 2)
                put_px(paint_buf, w, h, scale, x + k, y - 1, 255, 255, 255,
                       clip_x, clip_y, clip_w, clip_h);
        }
        int icon = 0;
        int ir = 255, ig = 255, ib = 255;
        if (s->burn) { icon = 1; ir = 255; ig = 80; ib = 20; }
        else if (s->freeze) { icon = 2; ir = 140; ig = 210; ib = 255; }
        else if (s->shock) { icon = 3; ir = 255; ig = 240; ib = 60; }
        else if (s->poison) { icon = 4; ir = 80; ig = 220; ib = 40; }
        if (icon) {
            for (int k = 0; k < 3; k++)
                put_px(paint_buf, w, h, scale, x + 17, y + 2 + k, ir, ig, ib,
                       clip_x, clip_y, clip_w, clip_h);
            put_px(paint_buf, w, h, scale, x + 16, y + 3, ir, ig, ib, clip_x, clip_y, clip_w, clip_h);
            put_px(paint_buf, w, h, scale, x + 18, y + 3, ir, ig, ib, clip_x, clip_y, clip_w, clip_h);
        }
    }

    if (status_on && (hero_burn || hero_freeze || hero_shock || hero_poison)) {
        int hx = 48 + (g->hero_scr_col + lo) * 8;
        int hy = 14 + g->hero_scr_row * 8;
        int hr = hero_burn ? 255 : hero_freeze ? 140 : hero_shock ? 255 : 80;
        int hg = hero_burn ? 70 : hero_freeze ? 210 : hero_shock ? 240 : 210;
        int hb = hero_burn ? 20 : hero_freeze ? 255 : hero_shock ? 60 : 40;
        for (int k = 0; k < 4; k++)
            put_px(paint_buf, w, h, scale, hx + 24, hy + k, hr, hg, hb,
                   clip_x, clip_y, clip_w, clip_h);
    }

    for (int i = 0; i < ncues; i++) {
        int r = (cues[i].rgb >> 16) & 255;
        int gc = (cues[i].rgb >> 8) & 255;
        int b = cues[i].rgb & 255;
        int cx0 = cues[i].x + lo * 8;
        int cy0 = cues[i].y;
        if (cues[i].kind == 0)
            draw_num(paint_buf, w, h, scale, cx0, cy0, cues[i].value,
                     r, gc, b, clip_x, clip_y, clip_w, clip_h);
        else {
            for (int k = -1; k <= 1; k++) {
                put_px(paint_buf, w, h, scale, cx0 + k, cy0, r, gc, b,
                       clip_x, clip_y, clip_w, clip_h);
                put_px(paint_buf, w, h, scale, cx0, cy0 + k, r, gc, b,
                       clip_x, clip_y, clip_w, clip_h);
            }
        }
    }
    return paint_buf;
}
