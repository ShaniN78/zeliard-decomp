/* parallax.c — see parallax.h.  Presentation only. */
#include "parallax.h"
#include "gfx.h"
#include "png.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const ParallaxTown TOWNS[PARALLAX_TOWNS] = {
    { 0, 1, 0, 114, "cmap", "castle",  "Felishika's Castle" },
    { 1, 1, 0, 215, "mrmp", "muralla", "Muralla Town" },
    { 2, 2, 1, 215, "stmp", "satono",  "Satono Town" },
    { 3, 3, 0, 152, "bsmp", "bosque",  "Bosque" },
    { 4, 4, 1, 227, "hlmp", "helada",  "Helada Town" },
    { 5, 5, 1, 270, "tmmp", "tumba",   "Tumba Town" },
    { 6, 6, 1, 215, "drmp", "dorado",  "Dorado Town" },
    { 7, 7, 0, 280, "llmp", "llama",   "Llama Town" },
    { 8, 8, 1, 320, "prmp", "pureza",  "Pureza Town" },
    { 9, 9, 0, 215, "esmp", "esco",    "Esco" },
};

const ParallaxTown *parallax_town(int index)
{
    if (index < 0 || index >= PARALLAX_TOWNS) return NULL;
    return &TOWNS[index];
}

static int eq_i(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

const ParallaxTown *parallax_town_by_name(const char *name)
{
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < PARALLAX_TOWNS; i++)
        if (eq_i(name, TOWNS[i].stem) || eq_i(name, TOWNS[i].name) || eq_i(name, TOWNS[i].title))
            return &TOWNS[i];
    return NULL;
}

int parallax_town_scroll_px(const ParallaxTown *t)
{
    if (!t || t->width <= 36) return 0;
    return (t->width - 36) * 8;
}

int parallax_suppress(int enabled, int layers)
{
    return enabled && layers > 0;
}

/* ---------------------------------------------------------------- parse */

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

static void layer_init(ParallaxLayer *L)
{
    memset(L, 0, sizeof *L);
    L->alpha = 255;
    L->repeat_x = 1;
    L->repeat_y = 0;
    L->author_scale = PARALLAX_AUTHOR_SCALE;
    L->blend = PARALLAX_BLEND_NORMAL;
}

static int parse_on(const char *v, int *out)
{
    if (!strcmp(v, "1") || !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "true")) { *out = 1; return 1; }
    if (!strcmp(v, "0") || !strcmp(v, "off") || !strcmp(v, "no") || !strcmp(v, "false")) { *out = 0; return 1; }
    return 0;
}

static void layer_key(ParallaxLayer *L, const char *key, const char *val)
{
    if (!strcmp(key, "file")) { snprintf(L->file, sizeof L->file, "%s", val); return; }
    if (!strcmp(key, "factor")) { L->factor = strtod(val, NULL); return; }
    if (!strcmp(key, "factor_y")) { L->factor_y = strtod(val, NULL); return; }
    if (!strcmp(key, "y")) { L->y = atoi(val); return; }
    if (!strcmp(key, "repeat_x")) { int o = 1; if (parse_on(val, &o)) L->repeat_x = o; return; }
    if (!strcmp(key, "repeat_y")) { int o = 0; if (parse_on(val, &o)) L->repeat_y = o; return; }
    if (!strcmp(key, "name")) return;   /* art-pack label; not a drawing key */
    if (!strcmp(key, "autoscroll")) { L->autoscroll = strtod(val, NULL); return; }
    if (!strcmp(key, "alpha")) {
        /* A decimal is a fraction of full opacity (0.5 → 128, 1.0 → 255).
         * The integers 0 and 1 are those same fractions: alpha=1 is fully
         * opaque, not one count out of 255.  Integers 2..255 stay bytes. */
        if (strchr(val, '.')) {
            double a = strtod(val, NULL);
            if (a < 0) a = 0;
            if (a > 1) a = 1;
            L->alpha = (int)(a * 255 + 0.5);
        } else {
            int a = atoi(val);
            if (a <= 0) L->alpha = 0;
            else if (a == 1) L->alpha = 255;
            else {
                if (a > 255) a = 255;
                L->alpha = a;
            }
        }
        return;
    }
    if (!strcmp(key, "blend")) {
        L->blend = (!strcmp(val, "add") || !strcmp(val, "additive")) ? PARALLAX_BLEND_ADD : PARALLAX_BLEND_NORMAL;
        return;
    }
    if (!strcmp(key, "scale")) {
        int s = atoi(val);
        if (s < 1) s = 1;
        if (s > 8) s = 8;
        L->author_scale = s;
        return;
    }
    if (key[0]) fprintf(stderr, "[parallax] unknown key '%s' (ignored)\n", key);
}

int parallax_parse(ParallaxSet *s, const char *text)
{
    if (!s) return -1;
    parallax_set_free(s);
    memset(s, 0, sizeof *s);
    if (!text) return -1;
    ParallaxLayer cur;
    int have = 0, any = 0;
    layer_init(&cur);
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t n = eol ? (size_t)(eol - p) : strlen(p);
        char line[512];
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        p = eol ? eol + 1 : p + n;
        char *t = trim(line);
        if (!*t || *t == '#' || *t == ';') continue;
        if (*t == '[') {
            if (have && s->n < PARALLAX_LAYERS) s->layer[s->n++] = cur;
            have = 1;
            any = 1;
            layer_init(&cur);
            continue;
        }
        char *eq = strchr(t, '=');
        if (!eq || !have) continue;
        *eq = 0;
        layer_key(&cur, trim(t), trim(eq + 1));
    }
    if (have && s->n < PARALLAX_LAYERS) s->layer[s->n++] = cur;
    return any ? s->n : -1;
}

int parallax_layer_rgba(ParallaxSet *s, int i, const uint8_t *rgba, int w, int h)
{
    if (!s || i < 0 || i >= s->n || !rgba || w < 1 || h < 1) return 0;
    uint8_t *copy = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!copy) return 0;
    memcpy(copy, rgba, (size_t)w * (size_t)h * 4);
    free(s->layer[i].rgba);
    s->layer[i].rgba = copy;
    s->layer[i].w = w;
    s->layer[i].h = h;
    return 1;
}

void parallax_set_free(ParallaxSet *s)
{
    if (!s) return;
    for (int i = 0; i < s->n; i++) free(s->layer[i].rgba);
    memset(s, 0, sizeof *s);
}

/* ---------------------------------------------------------------- math */

double parallax_png_x(double view_local_out, double cam_src, double factor,
                      double autoscroll, double seconds,
                      int present_scale, int author_scale)
{
    if (present_scale < 1) present_scale = 1;
    if (author_scale < 1) author_scale = 1;
    double out = view_local_out + cam_src * factor * (double)present_scale + autoscroll * seconds;
    return out * (double)author_scale / (double)present_scale;
}

int parallax_wrap(int x, int w)
{
    if (w <= 0) return 0;
    int m = x % w;
    if (m < 0) m += w;
    return m;
}

int parallax_unwrap(int *acc, int *prev, int *have, int cell, int period)
{
    if (!acc || !prev || !have) return cell;
    if (!*have) {
        *have = 1;
        *prev = cell;
        *acc = cell;
        return cell;
    }
    int d = cell - *prev;
    if (period > 1) {
        d %= period;
        if (d < 0) d += period;
        if (d > period / 2) d -= period;
    }
    *acc += d;
    *prev = cell;
    return *acc;
}

double parallax_camera(int prev_scene, int curr_scene, double prev_cam, double curr_cam, double alpha)
{
    if (prev_scene != curr_scene) return curr_cam;
    if (alpha <= 0) return prev_cam;
    if (alpha >= 1) return curr_cam;
    return curr_cam + (prev_cam - curr_cam) * (1.0 - alpha);
}

/* ---------------------------------------------------------------- library */

#define PARALLAX_SETS 32

static ParallaxSet sets[PARALLAX_SETS];
static int nsets;
static int enabled = 1;
/* Town tile pixels painted in the original navy sky show the layers.
 * On by default; parallax_sky=off in zeliard.ini restores the solid colour. */
static int sky_through = 1;

void parallax_set_sky(int on) { sky_through = on != 0; }
int  parallax_sky_on(void) { return sky_through; }

int parallax_town_rows(void)
{
    return sky_through ? PARALLAX_TOWN_TILE_H : PARALLAX_TOWN_H;
}

int parallax_punch_sky(uint8_t px)
{
    if (!sky_through) return 0;
    gfx_pal_init();
    const uint8_t *c = PAL_RGB[px & 63];
    return c[0] == 0 && c[1] == 0 && c[2] == 125;
}

static struct {
    const uint8_t *indexed;
    int sw, sh;
    int kind, scene;
    double cam_x, cam_y, time_s;
    int rx, ry, rw, rh;
    int live;
} arm;

void parallax_set_enabled(int on) { enabled = on != 0; }
int  parallax_enabled(void) { return enabled; }

static void cave_mask_clear(void);

void parallax_reset(void)
{
    for (int i = 0; i < nsets; i++) parallax_set_free(&sets[i]);
    nsets = 0;
    cave_mask_clear();
    parallax_protect_reset();
    memset(&arm, 0, sizeof arm);
}

static ParallaxSet *find_id(int kind, const char *id)
{
    for (int i = 0; i < nsets; i++)
        if (sets[i].kind == kind && eq_i(sets[i].id, id)) return &sets[i];
    return NULL;
}

static void slashify(char *s)
{
    for (; *s; s++) if (*s == '\\') *s = '/';
}

static const char *kind_name(int kind)
{
    return kind == PARALLAX_TOWN ? "town" : "cave";
}

static int load_layer_files(ParallaxSet *s, const char *dir, int kind, const char *id)
{
    int got = 0;
    for (int i = 0; i < s->n; i++) {
        if (!s->layer[i].file[0]) continue;
        char path[512];
        snprintf(path, sizeof path, "%s/%s", dir, s->layer[i].file);
        slashify(path);
        int w = 0, h = 0;
        if (png_peek_size(path, &w, &h) != 0) {
            fprintf(stderr, "[parallax] %s %s: cannot load %s\n", kind_name(kind), id, s->layer[i].file);
            continue;
        }
        snprintf(s->layer[i].path, sizeof s->layer[i].path, "%s", path);
        s->layer[i].w = w;
        s->layer[i].h = h;
        got++;
    }
    return got;
}

static int load_ini(int kind, const char *id, const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/layers.ini", dir);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char text[8192];
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    if (nsets >= PARALLAX_SETS) return 0;
    ParallaxSet *s = find_id(kind, id);
    if (!s) s = &sets[nsets++];
    else parallax_set_free(s);
    if (parallax_parse(s, text) < 0) {
        if (s == &sets[nsets - 1]) nsets--;
        return 0;
    }
    s->kind = kind;
    snprintf(s->id, sizeof s->id, "%s", id);
    load_layer_files(s, dir, kind, id);
    /* a layer with no pixels does not count as content */
    int w = 0;
    for (int i = 0; i < s->n; i++)
        if (s->layer[i].rgba || s->layer[i].path[0]) s->layer[w++] = s->layer[i];
        else free(s->layer[i].rgba);
    s->n = w;
    if (w > 0)
        fprintf(stderr, "[parallax] %s %s: %d layer%s\n", kind_name(kind), id, w, w == 1 ? "" : "s");
    if (!w) {
        parallax_set_free(s);
        if (s == &sets[nsets - 1]) nsets--;
        else *s = sets[--nsets];
    }
    return w > 0;
}

static void scan_kind(const char *root, const char *kind_name, int kind)
{
    char dir[512];
    snprintf(dir, sizeof dir, "%s/parallax/%s", root, kind_name);
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char sub[512];
        snprintf(sub, sizeof sub, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(sub, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        load_ini(kind, e->d_name, sub);
    }
    closedir(d);
}

int parallax_scan(const char *root)
{
    if (!root || !root[0]) return 0;
    int before = nsets;
    scan_kind(root, "town", PARALLAX_TOWN);
    scan_kind(root, "cave", PARALLAX_CAVE);
    int added = 0;
    for (int i = before; i < nsets; i++) added += sets[i].n > 0;
    return added;
}

const ParallaxSet *parallax_for_town(int index)
{
    if (!enabled) return NULL;
    char num[8];
    snprintf(num, sizeof num, "%d", index);
    /* index, then the file stem, then the place name, then default.
     * Stopping at default first would hide a stem or place folder. */
    const ParallaxSet *s = find_id(PARALLAX_TOWN, num);
    const ParallaxTown *t = parallax_town(index);
    if ((!s || s->n < 1) && t) s = find_id(PARALLAX_TOWN, t->stem);
    if ((!s || s->n < 1) && t) s = find_id(PARALLAX_TOWN, t->name);
    if (!s || s->n < 1) s = find_id(PARALLAX_TOWN, "default");
    return (s && s->n > 0) ? s : NULL;
}

/* "MP21" / "mp2d" -> "mp20", the cavern's first map.  A name that is already
 * that map, or that is not MPnx, has no further root. */
static int cave_root_id(const char *map, char *out, size_t n)
{
    if (!map || strlen(map) != 4) return 0;
    if (tolower((unsigned char)map[0]) != 'm' || tolower((unsigned char)map[1]) != 'p') return 0;
    if (tolower((unsigned char)map[3]) == '0') return 0;
    snprintf(out, n, "mp%c0", (char)tolower((unsigned char)map[2]));
    return 1;
}

const ParallaxSet *parallax_for_cave(const char *map_name)
{
    if (!enabled || !map_name || !map_name[0]) return NULL;
    const ParallaxSet *s = find_id(PARALLAX_CAVE, map_name);
    if (s && s->n > 0) return s;
    char root[8];
    if (cave_root_id(map_name, root, sizeof root)) {
        s = find_id(PARALLAX_CAVE, root);
        if (s && s->n > 0) return s;
    }
    s = find_id(PARALLAX_CAVE, "default");
    return (s && s->n > 0) ? s : NULL;
}

/* Cavern empty-cell mask.  1 = ring value 0.  Copied so the caller's buffer
 * can die before the composite.  cell_ox/oy shifts the cells by the smooth
 * scroll, matching where render.c blitted them. */
static uint8_t cave_cells[PARALLAX_CAVE_ROWS * PARALLAX_CAVE_COLS];
static int cave_cells_on, cave_ox, cave_oy;
static uint64_t cave_open[PARALLAX_CAVE_ROWS * PARALLAX_CAVE_COLS];

static void cave_mask_clear(void)
{
    cave_cells_on = 0;
    cave_ox = cave_oy = 0;
}

static void cave_mask_set(const uint8_t *cells, int ox, int oy)
{
    cave_mask_clear();
    if (!cells) return;
    memcpy(cave_cells, cells, sizeof cave_cells);
    cave_ox = ox;
    cave_oy = oy;
    cave_cells_on = 1;
}

/* Colour 0 is both a sky hole and the fill vid_window uses for a box.
 * Pixels a box painted this frame are marked here so hole_at leaves them.
 * 320x200 matches the MCGA frame vid_window addresses (TEXT_W / TEXT_H). */
static uint8_t solid[200 * 320];

void parallax_protect_reset(void)
{
    memset(solid, 0, sizeof solid);
}

void parallax_protect_rect(int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w, y1 = y + h;
    if (x0 >= 320 || y0 >= 200) return;
    if (x1 > 320) x1 = 320;
    if (y1 > 200) y1 = 200;
    if (x1 <= x0 || y1 <= y0) return;
    for (int yy = y0; yy < y1; yy++)
        memset(solid + (size_t)yy * 320 + x0, 1, (size_t)(x1 - x0));
}

static int painted_solid(int sx, int sy)
{
    if ((unsigned)sx >= 320u || (unsigned)sy >= 200u) return 0;
    return solid[(size_t)sy * 320 + sx] != 0;
}

void parallax_arm(const uint8_t *indexed, int sw, int sh, int kind, int scene,
                  double cam_x, double cam_y, double time_s,
                  int rx, int ry, int rw, int rh)
{
    cave_mask_clear();
    parallax_protect_reset();
    memset(&arm, 0, sizeof arm);
    if (!enabled || !indexed || sw < 1 || sh < 1 || rw < 1 || rh < 1) return;
    const ParallaxSet *s = kind == PARALLAX_TOWN ? parallax_for_town(scene)
                         : kind == PARALLAX_CAVE ? NULL : NULL;
    if (kind == PARALLAX_CAVE) {
        /* scene is not a name; the caller stored the choice by arming only when a set exists */
    }
    (void)s;
    arm.indexed = indexed;
    arm.sw = sw; arm.sh = sh;
    arm.kind = kind; arm.scene = scene;
    arm.cam_x = cam_x; arm.cam_y = cam_y; arm.time_s = time_s;
    arm.rx = rx; arm.ry = ry; arm.rw = rw; arm.rh = rh;
    arm.live = 1;
}

int parallax_hides_backdrop(void)
{
    if (!enabled || !arm.live || arm.kind != PARALLAX_TOWN) return 0;
    const ParallaxSet *s = parallax_for_town(arm.scene);
    return parallax_suppress(1, s ? s->n : 0);
}

/* The cave set is chosen by name, which arm's scene int cannot hold.  The
 * draw path calls parallax_arm_cave instead when it has a map name. */
static const ParallaxSet *cave_armed;

void parallax_arm_cave(const uint8_t *indexed, int sw, int sh, const char *map_name,
                       double cam_x, double cam_y, double time_s,
                       int rx, int ry, int rw, int rh,
                       const uint8_t *empty_cells, int cell_ox, int cell_oy)
{
    cave_armed = parallax_for_cave(map_name);
    if (!cave_armed) { parallax_arm(NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); return; }
    parallax_arm(indexed, sw, sh, PARALLAX_CAVE, 0, cam_x, cam_y, time_s, rx, ry, rw, rh);
    cave_mask_set(empty_cells, cell_ox, cell_oy);
}

static const ParallaxSet *armed_set(void)
{
    if (!arm.live || !enabled) return NULL;
    if (arm.kind == PARALLAX_TOWN) return parallax_for_town(arm.scene);
    if (arm.kind == PARALLAX_CAVE) return cave_armed ? cave_armed : NULL;
    return NULL;
}

static uint8_t *comp_buf;
static size_t comp_cap;

static int src_is0(int x, int y)
{
    if (!arm.indexed || x < 0 || y < 0 || x >= arm.sw || y >= arm.sh) return 0;
    return arm.indexed[(size_t)y * arm.sw + x] == 0;
}

/* Which pixels of each cave cell may open.  An empty cell (mask 1) opens
 * every 0.  A rock cell opens only the 4-connected black component that
 * touches an adjacent empty cell, so dither in the middle of the tile stays. */
static void build_cave_open(void)
{
    if (!cave_cells_on) return;
    for (int sr = 0; sr < PARALLAX_CAVE_ROWS; sr++) {
        for (int sc = 0; sc < PARALLAX_CAVE_COLS; sc++) {
            int i = sr * PARALLAX_CAVE_COLS + sc;
            if (cave_cells[i]) { cave_open[i] = ~(uint64_t)0; continue; }
            int x0 = arm.rx + sc * 8 + cave_ox;
            int y0 = arm.ry + sr * 8 + cave_oy;
            uint8_t blk[64], seen[64];
            memset(seen, 0, sizeof seen);
            for (int p = 0; p < 64; p++)
                blk[p] = (uint8_t)src_is0(x0 + p % 8, y0 + p / 8);
            int left  = sc > 0 && cave_cells[i - 1];
            int right = sc + 1 < PARALLAX_CAVE_COLS && cave_cells[i + 1];
            int up    = sr > 0 && cave_cells[i - PARALLAX_CAVE_COLS];
            int down  = sr + 1 < PARALLAX_CAVE_ROWS && cave_cells[i + PARALLAX_CAVE_COLS];
            int stack[64], n = 0;
            for (int p = 0; p < 64; p++) {
                if (!blk[p]) continue;
                int r = p / 8, k = p % 8;
                if ((k == 0 && left) || (k == 7 && right) || (r == 0 && up) || (r == 7 && down)) {
                    seen[p] = 1;
                    stack[n++] = p;
                }
            }
            while (n > 0) {
                int p = stack[--n];
                int r = p / 8, k = p % 8;
                static const int rd[4] = { -1, 1, 0, 0 };
                static const int kd[4] = { 0, 0, -1, 1 };
                for (int d = 0; d < 4; d++) {
                    int rr = r + rd[d], kk = k + kd[d];
                    if ((unsigned)rr > 7 || (unsigned)kk > 7) continue;
                    int q = rr * 8 + kk;
                    if (!blk[q] || seen[q]) continue;
                    seen[q] = 1;
                    stack[n++] = q;
                }
            }
            uint64_t bits = 0;
            for (int p = 0; p < 64; p++) if (seen[p]) bits |= (uint64_t)1 << p;
            cave_open[i] = bits;
        }
    }
}

static int cave_mask_hole(int sx, int sy)
{
    int dx = sx - arm.rx - cave_ox;
    int dy = sy - arm.ry - cave_oy;
    if (dx < 0 || dy < 0) return 0;
    int sc = dx / 8, sr = dy / 8;
    if (sc >= PARALLAX_CAVE_COLS || sr >= PARALLAX_CAVE_ROWS) return 0;
    int bit = (dy % 8) * 8 + (dx % 8);
    return (int)((cave_open[sr * PARALLAX_CAVE_COLS + sc] >> bit) & 1);
}

static int hole_at(int sx, int sy)
{
    if (sx < arm.rx || sy < arm.ry || sx >= arm.rx + arm.rw || sy >= arm.ry + arm.rh) return 0;
    if (sx < 0 || sy < 0 || sx >= arm.sw || sy >= arm.sh) return 0;
    /* A dialog, menu or message box cleared this pixel to 0 on purpose.
     * The sky around the box is still a hole; the interior stays black. */
    if (painted_solid(sx, sy)) return 0;
    /* 0 is the cleared backdrop (town) or an empty cavern cell.  Tagged
     * backdrop pixels (0x80 / 0xC0) are the same window if the indexed frame
     * was not cleared, so a layer still replaces them and not the near strips,
     * which sit below y142.  With a cave mask, a 0 inside a rock tile is a
     * hole only when it connects to an empty cell. */
    uint8_t p = arm.indexed[(size_t)sy * arm.sw + sx];
    if (p == 0) {
        if (arm.kind == PARALLAX_CAVE && cave_cells_on) return cave_mask_hole(sx, sy);
        return 1;
    }
    if (arm.kind == PARALLAX_TOWN && sy < 142 && ((p & 0xC0) == 0x80 || (p & 0xC0) == 0xC0)) return 1;
    return 0;
}

static void ensure_layer(ParallaxLayer *L)
{
    if (L->rgba || !L->path[0]) return;
    uint8_t *rgba = NULL;
    int w = 0, h = 0;
    if (png_read_rgba(L->path, &rgba, &w, &h) != 0 || !rgba) {
        fprintf(stderr, "[parallax] cannot load %s\n", L->path);
        L->path[0] = 0;
        return;
    }
    L->rgba = rgba;
    L->w = w;
    L->h = h;
}

static void sample_layer(ParallaxLayer *L, int present_scale, double time_s,
                         int local_x, int local_y, uint8_t *px)
{
    px[3] = 0;
    ensure_layer(L);
    if (!L->rgba || L->w < 1 || L->h < 1) return;
    double gx = parallax_png_x(local_x, arm.cam_x, L->factor, L->autoscroll, time_s, present_scale, L->author_scale);
    double gy = parallax_png_x(local_y - L->y, arm.cam_y, L->factor_y, 0, 0, present_scale, L->author_scale);
    int ix = (int)(gx < 0 ? gx - 0.999 : gx);   /* floor, so a fraction scrolls smoothly */
    int iy = (int)(gy < 0 ? gy - 0.999 : gy);
    if (L->repeat_x) ix = parallax_wrap(ix, L->w);
    else if (ix < 0 || ix >= L->w) return;
    if (L->repeat_y) iy = parallax_wrap(iy, L->h);
    else if (iy < 0 || iy >= L->h) return;
    const uint8_t *s = L->rgba + ((size_t)iy * L->w + ix) * 4;
    int a = s[3] * L->alpha / 255;
    px[0] = s[0]; px[1] = s[1]; px[2] = s[2]; px[3] = (uint8_t)a;
}

const uint8_t *parallax_composite(const uint8_t *rgb, int dw, int dh)
{
    const ParallaxSet *cset = armed_set();
    ParallaxSet *set = NULL;
    for (int i = 0; cset && i < nsets; i++) if (&sets[i] == cset) { set = &sets[i]; break; }
    if (!set || set->n < 1 || !rgb || dw < 1 || dh < 1 || !arm.indexed) return rgb;
    int present = dw / arm.sw;
    if (present < 1 || dw % arm.sw || dh % arm.sh) present = 0;
    /* Non-uniform video modes (EGA is 2x wide and 1x tall) still map. */
    int vx0 = arm.rx * dw / arm.sw;
    int vy0 = arm.ry * dh / arm.sh;
    int vx1 = (arm.rx + arm.rw) * dw / arm.sw;
    int vy1 = (arm.ry + arm.rh) * dh / arm.sh;
    if (vx1 > dw) vx1 = dw;
    if (vy1 > dh) vy1 = dh;
    /* The stone frame is not a backdrop.  On the 320x200 picture the armed
     * window is already inside the playfield; this keeps a wider rect, or a
     * fractional camera that the caller expressed as a larger window, from
     * painting into the frame.  Smaller test pictures are left alone. */
    if (arm.sw == 320 && arm.sh == 200) {
        int px0 = PARALLAX_SRC_X * dw / arm.sw;
        int py0 = PARALLAX_SRC_Y * dh / arm.sh;
        int px1 = (PARALLAX_SRC_X + PARALLAX_VIEW_W) * dw / arm.sw;
        int py1 = (PARALLAX_SRC_Y + PARALLAX_CAVE_H) * dh / arm.sh;
        if (vx0 < px0) vx0 = px0;
        if (vy0 < py0) vy0 = py0;
        if (vx1 > px1) vx1 = px1;
        if (vy1 > py1) vy1 = py1;
    }
    if (present < 1) present = dw > arm.sw ? dw / arm.sw : 1;

    size_t n = (size_t)dw * (size_t)dh * 3;
    if (comp_cap < n) {
        uint8_t *p = (uint8_t *)realloc(comp_buf, n);
        if (!p) return rgb;
        comp_buf = p;
        comp_cap = n;
    }
    memcpy(comp_buf, rgb, n);
    if (arm.kind == PARALLAX_CAVE && cave_cells_on) build_cave_open();
    int painted = 0;
    for (int oy = vy0; oy < vy1; oy++) {
        int sy = oy * arm.sh / dh;
        for (int ox = vx0; ox < vx1; ox++) {
            int sx = ox * arm.sw / dw;
            if (!hole_at(sx, sy)) continue;
            uint8_t dst[4];
            dst[0] = comp_buf[((size_t)oy * dw + ox) * 3];
            dst[1] = comp_buf[((size_t)oy * dw + ox) * 3 + 1];
            dst[2] = comp_buf[((size_t)oy * dw + ox) * 3 + 2];
            for (int i = 0; i < set->n; i++) {
                uint8_t src[4];
                sample_layer(&set->layer[i], present, arm.time_s, ox - vx0, oy - vy0, src);
                if (!src[3]) continue;
                if (set->layer[i].blend == PARALLAX_BLEND_ADD) {
                    int a = src[3];
                    dst[0] = (uint8_t)(dst[0] + src[0] * a / 255 > 255 ? 255 : dst[0] + src[0] * a / 255);
                    dst[1] = (uint8_t)(dst[1] + src[1] * a / 255 > 255 ? 255 : dst[1] + src[1] * a / 255);
                    dst[2] = (uint8_t)(dst[2] + src[2] * a / 255 > 255 ? 255 : dst[2] + src[2] * a / 255);
                } else {
                    int a = src[3];
                    dst[0] = (uint8_t)((src[0] * a + dst[0] * (255 - a)) / 255);
                    dst[1] = (uint8_t)((src[1] * a + dst[1] * (255 - a)) / 255);
                    dst[2] = (uint8_t)((src[2] * a + dst[2] * (255 - a)) / 255);
                }
            }
            uint8_t *d = comp_buf + ((size_t)oy * dw + ox) * 3;
            d[0] = dst[0]; d[1] = dst[1]; d[2] = dst[2];
            painted = 1;
        }
    }
    return painted ? comp_buf : rgb;
}
