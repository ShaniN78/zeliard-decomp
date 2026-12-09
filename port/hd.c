/* hd.c — see hd.h. */
#include "hd.h"
#include "interp.h"
#include "png.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define HD_MAX_IMG  16384
#define HD_HASH     32768          /* power of two; open-addressed index of imgs */
#define HD_MAX_NOTE 8192
#define HD_SCALE_MAX 6

typedef struct HdImg {
    int kind, a, b;
    int w, h, logical_w;
    uint8_t *rgba;
} HdImg;

typedef struct HdNote {
    int kind, a, b;
    int x, y, w, h;
    int img;
    uint8_t mask[64];
    int use_mask;
    double fx, fy;          /* fractional source pixels the blitter could not place */
    int sprite;             /* 1 = slide at output scale; 0 = a tile, snapped to the cell */
} HdNote;

static HdImg imgs[HD_MAX_IMG];
static int nimg;
/* hidx[i] is imgs index + 1, or 0 when the slot is empty. */
static int hidx[HD_HASH];
static int scale = 1;
static HdNote notes[HD_MAX_NOTE];
static int nnote;
static uint8_t *out_buf;
static size_t out_cap;
static uint8_t *claim;

int hd_active(void) { return nimg > 0; }
int hd_scale(void) { return scale < 1 ? 1 : scale; }

void hd_reset(void)
{
    for (int i = 0; i < nimg; i++) free(imgs[i].rgba);
    nimg = 0;
    scale = 1;
    nnote = 0;
    memset(hidx, 0, sizeof hidx);
}

static unsigned hd_hash(int kind, int a, int b)
{
    unsigned h = (unsigned)kind * 0x9E3779B1u;
    h ^= (unsigned)a + 0x9E3779B9u + (h << 6) + (h >> 2);
    h ^= (unsigned)b + 0x9E3779B9u + (h << 6) + (h >> 2);
    return h;
}

static void index_img(int slot)
{
    unsigned i = hd_hash(imgs[slot].kind, imgs[slot].a, imgs[slot].b) & (HD_HASH - 1);
    for (int n = 0; n < HD_HASH; n++) {
        if (!hidx[i]) { hidx[i] = slot + 1; return; }
        i = (i + 1) & (HD_HASH - 1);
    }
}

static int find_img(int kind, int a, int b)
{
    unsigned i = hd_hash(kind, a, b) & (HD_HASH - 1);
    for (int n = 0; n < HD_HASH; n++) {
        int slot = hidx[i] - 1;
        if (!hidx[i]) return -1;
        if (imgs[slot].kind == kind && imgs[slot].a == a && imgs[slot].b == b) return slot;
        i = (i + 1) & (HD_HASH - 1);
    }
    return -1;
}

void hd_add_rgba(int kind, int a, int b, const uint8_t *rgba, int w, int h, int logical_w)
{
    if (!rgba || w <= 0 || h <= 0 || logical_w <= 0) return;
    int slot = find_img(kind, a, b);
    int fresh = slot < 0;
    if (fresh) {
        if (nimg >= HD_MAX_IMG) {
            static int warned;
            if (!warned) {
                fprintf(stderr, "[hd] replacement limit is %d; further cells are dropped\n", HD_MAX_IMG);
                warned = 1;
            }
            return;
        }
        slot = nimg++;
    }
    uint8_t *copy = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!copy) {
        if (fresh) nimg--;
        return;
    }
    if (!fresh) free(imgs[slot].rgba);
    memcpy(copy, rgba, (size_t)w * (size_t)h * 4);
    imgs[slot].kind = kind;
    imgs[slot].a = a;
    imgs[slot].b = b;
    imgs[slot].w = w;
    imgs[slot].h = h;
    imgs[slot].logical_w = logical_w;
    imgs[slot].rgba = copy;
    if (fresh) index_img(slot);
    int s = w / logical_w;
    if (s < 1) s = 1;
    if (s > HD_SCALE_MAX) s = HD_SCALE_MAX;
    if (s > scale) scale = s;
}

static int hex2(const char *s, int *out)
{
    int v = 0;
    for (int i = 0; i < 2; i++) {
        char c = s[i];
        int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (d < 0) return 0;
        v = v * 16 + d;
    }
    *out = v;
    return 1;
}

static int mpp_index(const char *name)
{
    if (strncmp(name, "mpp", 3) != 0) return -1;
    if (name[3] >= '1' && name[3] <= '9' && name[4] == 0) return name[3] - '1';
    if ((name[3] == 'a' || name[3] == 'A') && name[4] == 0) return 9;
    if ((name[3] == 'b' || name[3] == 'B') && name[4] == 0) return 10;
    return -1;
}

/* Match a path relative to the art root.  Returns 1 and fills the key. */
static int parse_key(const char *rel, int *kind, int *a, int *b, int *logical)
{
    int cell = 0, bank = 0, set = 0;
    *a = 0;
    *b = 0;
    *logical = 8;
    if (strncmp(rel, "tiles/", 6) == 0) {
        const char *s = rel + 6;
        const char *sl = strchr(s, '/');
        if (!sl) return 0;
        char bankn[16];
        size_t n = (size_t)(sl - s);
        if (n >= sizeof bankn) return 0;
        memcpy(bankn, s, n);
        bankn[n] = 0;
        if (strncmp(sl, "/cell_", 6) != 0 || !hex2(sl + 6, &cell)) return 0;
        if (strcmp(sl + 8, ".png") != 0) return 0;
        if (!strcmp(bankn, "dchr")) { *kind = HD_DCHR; *b = cell; return 1; }
        bank = mpp_index(bankn);
        if (bank < 0) return 0;
        *kind = HD_TILE;
        *a = bank;
        *b = cell;
        return 1;
    }
    /* Table 3 is the hit flash.  It has to be tried before hero/cell_, and it
     * does not share that file: find_img matches `a` exactly, so a missing
     * flash PNG leaves the original pixels instead of the table-0 cell.
     * Tables 1 and 2 have no names and likewise keep the original. */
    if (strncmp(rel, "hero/flash/cell_", 16) == 0 && hex2(rel + 16, &cell) && !strcmp(rel + 18, ".png")) {
        *kind = HD_HERO; *a = 3; *b = cell; return 1;
    }
    if (strncmp(rel, "hero/cell_", 10) == 0 && hex2(rel + 10, &cell) && !strcmp(rel + 12, ".png")) {
        *kind = HD_HERO; *b = cell; return 1;
    }
    if (sscanf(rel, "enemy/bank%d/cell_%2x.png", &bank, &cell) == 2) {
        *kind = HD_ENEMY; *a = bank; *b = cell; return 1;
    }
    if (sscanf(rel, "town/tiles/%d/cell_%2x.png", &set, &cell) == 2) {
        *kind = HD_TOWN_TILE; *a = set; *b = cell; return 1;
    }
    if (sscanf(rel, "town/npc/%d/cell_%2x.png", &set, &cell) == 2) {
        *kind = HD_TOWN_NPC; *a = set; *b = cell; return 1;
    }
    if (strncmp(rel, "town/hero/cell_", 15) == 0 && hex2(rel + 15, &cell) && !strcmp(rel + 17, ".png")) {
        *kind = HD_TOWN_HERO; *b = cell; return 1;
    }
    /* set 0 is the y142 strip, set 1 is y150; each is fourteen 8 px slices. */
    {
        int n = 0;
        if (sscanf(rel, "town/strip/%d/cell_%2x.png%n", &set, &cell, &n) == 2 && rel[n] == 0
            && set >= 0 && set <= 1 && cell >= 0 && cell <= 0x0d) {
            *kind = HD_TOWN_STRIP; *a = set; *b = cell; return 1;
        }
    }
    if (!strcmp(rel, "screen/frame.png")) { *kind = HD_SCREEN; *logical = 320; return 1; }
    if (!strcmp(rel, "mouth/roka.png")) { *kind = HD_MOUTH; *logical = 224; return 1; }
    if (!strcmp(rel, "ui/encounter.png")) { *kind = HD_ENCNT; *logical = 224; return 1; }
    return 0;
}

static void consider(const char *root, const char *rel)
{
    int kind, a, b, logical;
    if (!parse_key(rel, &kind, &a, &b, &logical)) return;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    uint8_t *rgba = NULL;
    int w = 0, h = 0;
    if (png_read_rgba(path, &rgba, &w, &h) != 0) {
        fprintf(stderr, "[hd] cannot read %s\n", path);
        return;
    }
    hd_add_rgba(kind, a, b, rgba, w, h, logical);
    free(rgba);
}

static void walk(const char *root, const char *rel)
{
    char path[1024];
    if (rel[0]) snprintf(path, sizeof path, "%s/%s", root, rel);
    else snprintf(path, sizeof path, "%s", root);
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char child[1024];
        if (rel[0]) snprintf(child, sizeof child, "%s/%s", rel, e->d_name);
        else snprintf(child, sizeof child, "%s", e->d_name);
        char full[1024];
        snprintf(full, sizeof full, "%s/%s", root, child);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) walk(root, child);
        else if (S_ISREG(st.st_mode)) consider(root, child);
    }
    closedir(d);
}

int hd_load(const char *dir)
{
    if (!dir || !dir[0]) return 0;
    struct stat st;
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;
    int before = nimg;
    walk(dir, "");
    int added = nimg - before;
    if (added > 0)
        fprintf(stderr, "[hd] %d replacement%s from %s (scale %dx)\n",
                added, added == 1 ? "" : "s", dir, scale);
    return added;
}

void hd_begin(void) { nnote = 0; }

void hd_note(int kind, int a, int b, int x, int y, int w, int h, const uint8_t *mask)
{
    hd_note_frac(kind, a, b, x, y, w, h, mask, 0, 0, 0);
}

void hd_note_frac(int kind, int a, int b, int x, int y, int w, int h, const uint8_t *mask,
                  double fx, double fy, int sprite)
{
    /* No art and no fractional offset: nothing to remember.  That is the
     * verify path (hd_note), so an empty folder still records nothing. */
    if (w <= 0 || h <= 0 || nnote >= HD_MAX_NOTE) return;
    if (!nimg && fx == 0 && fy == 0) return;
    /* kind 0 is a claim-only rectangle (the message box): it keeps later art
     * from painting over UI that was drawn on top of the sprites. */
    int img = -1;
    if (kind) {
        img = find_img(kind, a, b);
        if (img < 0 && kind == HD_TILE && b >= 0x40) img = find_img(HD_DCHR, 0, b);
        /* An 8x8 blit with no art still has to be remembered when anything is
         * loaded, so it can keep a sprite in front of a replaced tile.  A large
         * rectangle (the frame, the cave mouth) is only worth recording when a
         * PNG exists for it. */
        if (img < 0 && (w != 8 || h != 8)) return;
    }
    HdNote *n = &notes[nnote++];
    n->kind = kind;
    n->a = a;
    n->b = b;
    n->x = x;
    n->y = y;
    n->w = w;
    n->h = h;
    n->img = img;
    n->use_mask = mask != NULL && w == 8 && h == 8;
    if (n->use_mask) memcpy(n->mask, mask, 64);
    n->fx = fx;
    n->fy = fy;
    n->sprite = sprite != 0;
}

/* Map one output pixel onto the PNG.  ox/oy are in the cell's scaled grid
 * (n->w * scale by n->h * scale), so a 32x32 PNG on an 8x8 cell keeps every
 * texel instead of collapsing to one colour per original pixel. */
static void sample_sub(const HdImg *im, int ox, int oy, int out_w, int out_h, uint8_t *rgba)
{
    if (out_w < 1) out_w = 1;
    if (out_h < 1) out_h = 1;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    if (ox >= out_w) ox = out_w - 1;
    if (oy >= out_h) oy = out_h - 1;
    long px = (long)ox * im->w / out_w;
    long py = (long)oy * im->h / out_h;
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px >= im->w) px = im->w - 1;
    if (py >= im->h) py = im->h - 1;
    memcpy(rgba, im->rgba + ((size_t)py * (size_t)im->w + (size_t)px) * 4, 4);
}

const uint8_t *hd_composite(const uint8_t *rgb, int w, int h, int *ow, int *oh)
{
    if (ow) *ow = w;
    if (oh) *oh = h;
    if (!nimg || !rgb || w <= 0 || h <= 0) return NULL;
    int useful = scale > 1;
    if (!useful) {
        for (int i = 0; i < nnote; i++) if (notes[i].img >= 0) { useful = 1; break; }
    }
    if (!useful) return NULL;
    int s = scale < 1 ? 1 : scale;
    if ((long)w * s > 4096 || (long)h * s > 4096) return NULL;
    int dw = w * s, dh = h * s;
    size_t need = (size_t)dw * (size_t)dh * 3;
    if (out_cap < need) {
        uint8_t *n = (uint8_t *)realloc(out_buf, need);
        if (!n) return NULL;
        out_buf = n;
        out_cap = need;
    }
    uint8_t *cbuf = (uint8_t *)realloc(claim, (size_t)dw * (size_t)dh);
    if (!cbuf) return NULL;
    claim = cbuf;
    memset(claim, 0, (size_t)dw * (size_t)dh);
    for (int y = 0; y < dh; y++) {
        const uint8_t *src = rgb + ((size_t)(y / s) * w) * 3;
        uint8_t *dst = out_buf + (size_t)y * dw * 3;
        for (int x = 0; x < dw; x++) {
            const uint8_t *p = src + (x / s) * 3;
            dst[x * 3] = p[0];
            dst[x * 3 + 1] = p[1];
            dst[x * 3 + 2] = p[2];
        }
    }
    for (int ni = nnote - 1; ni >= 0; ni--) {
        const HdNote *n = &notes[ni];
        const HdImg *im = n->img >= 0 ? &imgs[n->img] : NULL;
        /* Replacement art moves with the fractional offset.  A note with no
         * image stays on the snapped cell so its claim still covers the pixels
         * the blitter actually drew; hd_subpix_nudge slides those afterwards. */
        int oxs = im ? interp_output_shift(n->fx, s) : 0;
        int oys = im ? interp_output_shift(n->fy, s) : 0;
        for (int sy = 0; sy < n->h; sy++) {
            int fy = n->y + sy;
            if (fy < 0 || fy >= h) continue;
            for (int sx = 0; sx < n->w; sx++) {
                int fx = n->x + sx;
                if (fx < 0 || fx >= w) continue;
                if (n->use_mask && !n->mask[sy * 8 + sx]) continue;
                for (int dy = 0; dy < s; dy++) {
                    int yy = fy * s + dy + oys;
                    if (yy < 0 || yy >= dh) continue;
                    for (int dx = 0; dx < s; dx++) {
                        int xx = fx * s + dx + oxs;
                        if (xx < 0 || xx >= dw) continue;
                        size_t i = (size_t)yy * dw + xx;
                        if (claim[i]) continue;
                        uint8_t pix[4] = { 0, 0, 0, 0 };
                        if (im) sample_sub(im, sx * s + dx, sy * s + dy, n->w * s, n->h * s, pix);
                        /* A hole in a masked sprite is not a claim: the art
                         * behind this cell has to show through.  A note with
                         * no PNG still claims, so a sprite keeps its silhouette. */
                        if (im && n->use_mask && pix[3] == 0) continue;
                        claim[i] = 1;
                        if (!im || pix[3] == 0) continue;
                        uint8_t *d = out_buf + i * 3;
                        if (pix[3] == 255) { d[0] = pix[0]; d[1] = pix[1]; d[2] = pix[2]; }
                        else {
                            int a = pix[3];
                            d[0] = (uint8_t)((pix[0] * a + d[0] * (255 - a)) / 255);
                            d[1] = (uint8_t)((pix[1] * a + d[1] * (255 - a)) / 255);
                            d[2] = (uint8_t)((pix[2] * a + d[2] * (255 - a)) / 255);
                        }
                    }
                }
            }
        }
    }
    if (ow) *ow = dw;
    if (oh) *oh = dh;
    return out_buf;
}

/* Output-scale slide for sprites the 8x8 blitter had to snap.  See hd.h. */
static uint8_t *nudge_buf;
static size_t nudge_cap;

const uint8_t *hd_subpix_nudge(const uint8_t *rgb, int w, int h, int scale)
{
    if (!rgb || w < 1 || h < 1 || scale < 2 || nnote < 1) return rgb;
    int hs = hd_scale();
    if (hs < 1) hs = 1;
    int up = 1;
    if (scale % hs == 0) up = scale / hs;
    else { hs = 1; up = scale; }

    int any = 0;
    for (int i = 0; i < nnote && !any; i++) {
        if (!notes[i].sprite) continue;
        int ax = notes[i].img >= 0 ? interp_output_shift(notes[i].fx, hs) * up : 0;
        int ay = notes[i].img >= 0 ? interp_output_shift(notes[i].fy, hs) * up : 0;
        if (interp_output_shift(notes[i].fx, scale) != ax || interp_output_shift(notes[i].fy, scale) != ay)
            any = 1;
    }
    if (!any) return rgb;

    size_t n = (size_t)w * (size_t)h;
    if (nudge_cap < n * 3) {
        uint8_t *p = (uint8_t *)realloc(nudge_buf, n * 3);
        if (!p) return rgb;
        nudge_buf = p;
        nudge_cap = n * 3;
    }
    uint8_t *src = (uint8_t *)malloc(n * 3);
    uint8_t *wrote = (uint8_t *)calloc(n, 1);
    if (!src || !wrote) { free(src); free(wrote); return rgb; }
    memcpy(src, rgb, n * 3);
    memcpy(nudge_buf, rgb, n * 3);

    for (int pass = 0; pass < 2; pass++) {
        for (int ni = 0; ni < nnote; ni++) {
            const HdNote *note = &notes[ni];
            if (!note->sprite) continue;
            int ax = note->img >= 0 ? interp_output_shift(note->fx, hs) * up : 0;
            int ay = note->img >= 0 ? interp_output_shift(note->fy, hs) * up : 0;
            int dx = interp_output_shift(note->fx, scale) - ax;
            int dy = interp_output_shift(note->fy, scale) - ay;
            if (!dx && !dy) continue;
            for (int sy = 0; sy < note->h; sy++) {
                for (int sx = 0; sx < note->w; sx++) {
                    if (note->use_mask && !note->mask[sy * note->w + sx]) continue;
                    for (int py = 0; py < scale; py++) {
                        int y0 = (note->y + sy) * scale + py;
                        for (int px = 0; px < scale; px++) {
                            int x0 = (note->x + sx) * scale + px;
                            int xs = x0 + ax, ys = y0 + ay;          /* where it sits now */
                            int xd = xs + dx, yd = ys + dy;          /* where the fraction wants it */
                            if (pass == 0) {
                                if (xs < 0 || ys < 0 || xs >= w || ys >= h) continue;
                                if (xd < 0 || yd < 0 || xd >= w || yd >= h) continue;
                                size_t di = (size_t)yd * w + xd;
                                memcpy(nudge_buf + di * 3, src + ((size_t)ys * w + xs) * 3, 3);
                                wrote[di] = 1;
                            } else {
                                /* the trailing sliver: pixels the sprite left that nothing else covered */
                                if (xs < 0 || ys < 0 || xs >= w || ys >= h) continue;
                                size_t si = (size_t)ys * w + xs;
                                if (wrote[si]) continue;
                                int xb = xs - dx, yb = ys - dy;
                                const uint8_t *p = (xb >= 0 && yb >= 0 && xb < w && yb < h)
                                    ? src + ((size_t)yb * w + xb) * 3
                                    : src + si * 3;
                                memcpy(nudge_buf + si * 3, p, 3);
                                wrote[si] = 1;
                            }
                        }
                    }
                }
            }
        }
    }
    free(src);
    free(wrote);
    return nudge_buf;
}
