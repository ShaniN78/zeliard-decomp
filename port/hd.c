/* hd.c — see hd.h. */
#define _POSIX_C_SOURCE 200809L
#include "hd.h"
#include "interp.h"
#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <time.h>
#endif

#define HD_MAX_IMG  16384
#define HD_HASH     32768          /* power of two; open-addressed index of imgs */
#define HD_MAX_NOTE 8192
#define HD_SCALE_MAX 6

#define HD_MAX_ROOT 8

typedef struct HdImg {
    int kind, a, b;
    int w, h, logical_w;
    uint8_t *rgba;          /* NULL until the PNG is decoded */
    char *rel;              /* path under the root; NULL if pixels were adopted */
    int root;               /* index into roots[], or -1 */
    uint64_t mtime;
    uint32_t fsize;
} HdImg;

typedef struct HdRoot {
    char *dir;
    int pending;            /* file-backed images not decoded yet */
    uint64_t fp;
} HdRoot;

typedef struct HdNote {
    int kind, a, b;
    int x, y, w, h;
    int img;
    uint8_t mask[64];
    int use_mask;
    double fx, fy;          /* fractional source pixels the blitter could not place */
    int sprite;             /* 1 = slide at output scale; 0 = a tile, snapped to the cell */
    int verify;             /* src[] is the indexed colour this blit wrote */
    uint8_t src[64];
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
static uint16_t *cover;
static size_t cover_cap;
static const uint8_t *bound_ix;
static int bound_ix_w, bound_ix_h;
static int clip_x0, clip_y0, clip_x1, clip_y1;
static HdRoot roots[HD_MAX_ROOT];
static int nroots;
static int load_decodes;    /* PNG inflates since the last hd_load */
static int load_cache;      /* last hd_load took pixels from .cache.bin */

int hd_decode_count(void) { return load_decodes; }
int hd_cache_hit(void) { return load_cache; }

int hd_active(void) { return nimg > 0; }
int hd_scale(void) { return scale < 1 ? 1 : scale; }

void hd_reset(void)
{
    for (int i = 0; i < nimg; i++) { free(imgs[i].rgba); free(imgs[i].rel); }
    nimg = 0;
    scale = 1;
    nnote = 0;
    bound_ix = NULL;
    bound_ix_w = bound_ix_h = 0;
    clip_x0 = clip_y0 = clip_x1 = clip_y1 = 0;
    memset(hidx, 0, sizeof hidx);
    for (int i = 0; i < nroots; i++) free(roots[i].dir);
    nroots = 0;
    memset(roots, 0, sizeof roots);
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

int hd_loaded(int kind, int a, int b) { return find_img(kind, a, b) >= 0; }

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
    if (!fresh) {
        if (!imgs[slot].rgba && imgs[slot].root >= 0 && roots[imgs[slot].root].pending > 0)
            roots[imgs[slot].root].pending--;
        free(imgs[slot].rgba);
        free(imgs[slot].rel);
    }
    memcpy(copy, rgba, (size_t)w * (size_t)h * 4);
    imgs[slot].kind = kind;
    imgs[slot].a = a;
    imgs[slot].b = b;
    imgs[slot].w = w;
    imgs[slot].h = h;
    imgs[slot].logical_w = logical_w;
    imgs[slot].rgba = copy;
    imgs[slot].rel = NULL;
    imgs[slot].root = -1;
    imgs[slot].mtime = 0;
    imgs[slot].fsize = 0;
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
    /* Extra spells and weapons (extra.h).  The indexed picture still uses an
     * original sprite; the PNG replaces it when one was loaded. */
    {
        int id = 0, n = 0;
        if (sscanf(rel, "extra/spell/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id > 0) {
            *kind = HD_EXTRA; *a = 1; *b = id; *logical = 16; return 1;
        }
        if (sscanf(rel, "extra/proj/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id >= 0) {
            *kind = HD_EXTRA; *a = 2; *b = id; *logical = 16; return 1;
        }
        if (sscanf(rel, "extra/sword/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id > 0) {
            *kind = HD_EXTRA; *a = 3; *b = id; *logical = 32; return 1;
        }
        if (sscanf(rel, "extra/shield/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id > 0) {
            *kind = HD_EXTRA; *a = 4; *b = id; *logical = 16; return 1;
        }
        /* Tactical monsters (monsters_ext.h).  Absent files leave the tint. */
        if (sscanf(rel, "monster/arch/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id > 0) {
            *kind = HD_EXTRA; *a = 5; *b = id; *logical = 16; return 1;
        }
        if (sscanf(rel, "monster/elite/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id >= 0) {
            *kind = HD_EXTRA; *a = 6; *b = id; *logical = 16; return 1;
        }
        if (sscanf(rel, "monster/status/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id > 0) {
            *kind = HD_EXTRA; *a = 7; *b = id; *logical = 8; return 1;
        }
        if (sscanf(rel, "monster/bolt/%d.png%n", &id, &n) == 1 && rel[n] == 0 && id > 0) {
            *kind = HD_EXTRA; *a = 8; *b = id; *logical = 8; return 1;
        }
    }
    return 0;
}

/* One directory's listing, before pixels exist.  Sorted by rel so the cache
 * fingerprint does not depend on readdir order. */
typedef struct HdFile {
    char *rel;
    uint64_t mtime;
    uint32_t fsize;
    int kind, a, b, logical;
    int w, h;               /* from IHDR or the cache; 0 if not known yet */
} HdFile;

static double load_ms(void)
{
#ifdef _WIN32
    return (double)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
#endif
}

static uint64_t fnv_mix(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

static int file_cmp(const void *A, const void *B)
{
    const HdFile *a = (const HdFile *)A, *b = (const HdFile *)B;
    return strcmp(a->rel, b->rel);
}

static void note_scale(int w, int logical)
{
    int s = logical > 0 ? w / logical : 1;
    if (s < 1) s = 1;
    if (s > HD_SCALE_MAX) s = HD_SCALE_MAX;
    if (s > scale) scale = s;
}

/* Install one indexed file.  rgba is adopted (not copied); NULL leaves it lazy. */
static int index_file(int root, const HdFile *f, uint8_t *rgba)
{
    if (nimg >= HD_MAX_IMG && find_img(f->kind, f->a, f->b) < 0) {
        static int warned;
        if (!warned) {
            fprintf(stderr, "[hd] replacement limit is %d; further cells are dropped\n", HD_MAX_IMG);
            warned = 1;
        }
        free(rgba);
        return 0;
    }
    int slot = find_img(f->kind, f->a, f->b);
    int fresh = slot < 0;
    if (fresh) slot = nimg++;
    else {
        if (!imgs[slot].rgba && imgs[slot].root >= 0 && roots[imgs[slot].root].pending > 0)
            roots[imgs[slot].root].pending--;
        free(imgs[slot].rgba);
        free(imgs[slot].rel);
    }
    imgs[slot].kind = f->kind;
    imgs[slot].a = f->a;
    imgs[slot].b = f->b;
    imgs[slot].w = f->w;
    imgs[slot].h = f->h;
    imgs[slot].logical_w = f->logical;
    imgs[slot].rgba = rgba;
    imgs[slot].rel = strdup(f->rel);
    imgs[slot].root = root;
    imgs[slot].mtime = f->mtime;
    imgs[slot].fsize = f->fsize;
    if (!imgs[slot].rel) {
        free(imgs[slot].rgba);
        imgs[slot].rgba = NULL;
        if (fresh) nimg--;
        return 0;
    }
    if (fresh) index_img(slot);
    if (!rgba) roots[root].pending++;
    note_scale(f->w, f->logical);
    return 1;
}

static void put_u32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put_u64(uint8_t *p, uint64_t v) { put_u32(p, (uint32_t)v); put_u32(p + 4, (uint32_t)(v >> 32)); }
static uint32_t get_u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint64_t get_u64(const uint8_t *p) { return (uint64_t)get_u32(p) | ((uint64_t)get_u32(p + 4) << 32); }

static uint64_t fingerprint(const HdFile *files, int n)
{
    uint64_t h = 14695981039346656037ull;
    uint32_t c = (uint32_t)n;
    h = fnv_mix(h, &c, 4);
    for (int i = 0; i < n; i++) {
        h = fnv_mix(h, files[i].rel, strlen(files[i].rel));
        h = fnv_mix(h, &files[i].fsize, 4);
        h = fnv_mix(h, &files[i].mtime, 8);
    }
    return h;
}

static int cache_replace(const char *path, const char *tmp)
{
#ifdef _WIN32
    return MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return rename(tmp, path);
#endif
}

/* has_pixels: rewrite .cache.bin with RGBA.  Otherwise keys and IHDR sizes only,
 * so the next start does not open every PNG again. */
static void cache_write(int root, const HdFile *files, int n, int has_pixels)
{
    if (root < 0 || !roots[root].dir || n <= 0) return;
    char path[1024], tmp[1024];
    snprintf(path, sizeof path, "%s/.cache.bin", roots[root].dir);
    snprintf(tmp, sizeof tmp, "%s/.cache.bin.tmp", roots[root].dir);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    uint8_t hdr[24];
    memcpy(hdr, "ZELHDC1", 8);
    put_u32(hdr + 8, 1);
    put_u32(hdr + 12, (uint32_t)n);
    put_u64(hdr + 16, roots[root].fp);
    int ok = fwrite(hdr, 1, 24, f) == 24;
    ok = ok && fputc(has_pixels ? 1 : 0, f) != EOF;
    for (int i = 0; ok && i < n; i++) {
        const HdFile *e = &files[i];
        uint8_t rec[40];
        put_u32(rec, (uint32_t)e->kind);
        put_u32(rec + 4, (uint32_t)e->a);
        put_u32(rec + 8, (uint32_t)e->b);
        put_u32(rec + 12, (uint32_t)e->w);
        put_u32(rec + 16, (uint32_t)e->h);
        put_u32(rec + 20, (uint32_t)e->logical);
        put_u32(rec + 24, e->fsize);
        put_u64(rec + 28, e->mtime);
        uint32_t rl = (uint32_t)strlen(e->rel);
        put_u32(rec + 36, rl);
        ok = fwrite(rec, 1, 40, f) == 40 && fwrite(e->rel, 1, rl, f) == rl;
        if (ok && has_pixels) {
            int slot = find_img(e->kind, e->a, e->b);
            size_t nbytes = (size_t)e->w * (size_t)e->h * 4;
            if (slot < 0 || !imgs[slot].rgba) ok = 0;
            else ok = fwrite(imgs[slot].rgba, 1, nbytes, f) == nbytes;
        }
    }
    if (fclose(f) != 0) ok = 0;
    if (!ok || cache_replace(path, tmp) != 0) remove(tmp);
}

/* 1 = pixels returned in *out_rgba (n buffers, caller adopts them).
 * 0 = header matched, dimensions filled in, pixels still to be decoded.
 * -1 = miss.  Nothing is installed into the image table either way. */
static int cache_read(int root, HdFile *files, int n, uint8_t ***out_rgba)
{
    if (out_rgba) *out_rgba = NULL;
    char path[1024];
    snprintf(path, sizeof path, "%s/.cache.bin", roots[root].dir);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t hdr[24];
    if (fread(hdr, 1, 24, f) != 24 || memcmp(hdr, "ZELHDC1", 8) != 0 || get_u32(hdr + 8) != 1
        || get_u32(hdr + 12) != (uint32_t)n || get_u64(hdr + 16) != roots[root].fp) {
        fclose(f);
        return -1;
    }
    int has_pixels = fgetc(f);
    if (has_pixels != 0 && has_pixels != 1) { fclose(f); return -1; }
    uint8_t **rgba = NULL;
    if (has_pixels) {
        rgba = (uint8_t **)calloc((size_t)n, sizeof *rgba);
        if (!rgba) { fclose(f); return -1; }
    }
    for (int i = 0; i < n; i++) {
        uint8_t rec[40];
        if (fread(rec, 1, 40, f) != 40) goto bad;
        uint32_t rl = get_u32(rec + 36);
        if (rl == 0 || rl > 1024) goto bad;
        char rel[1025];
        if (fread(rel, 1, rl, f) != rl) goto bad;
        rel[rl] = 0;
        if (strcmp(rel, files[i].rel) != 0 || get_u32(rec + 24) != files[i].fsize
            || get_u64(rec + 28) != files[i].mtime) goto bad;
        files[i].w = (int)get_u32(rec + 12);
        files[i].h = (int)get_u32(rec + 16);
        if (files[i].w <= 0 || files[i].h <= 0 || files[i].w > 4096 || files[i].h > 4096) goto bad;
        if (has_pixels) {
            size_t nbytes = (size_t)files[i].w * (size_t)files[i].h * 4;
            rgba[i] = (uint8_t *)malloc(nbytes ? nbytes : 1);
            if (!rgba[i] || fread(rgba[i], 1, nbytes, f) != nbytes) goto bad;
        }
    }
    fclose(f);
    if (out_rgba) *out_rgba = rgba;
    return has_pixels ? 1 : 0;
bad:
    if (rgba) { for (int i = 0; i < n; i++) free(rgba[i]); free(rgba); }
    fclose(f);
    return -1;
}

static void ensure(HdImg *im)
{
    if (im->rgba || !im->rel || im->root < 0 || !roots[im->root].dir) return;
    char full[1024];
    snprintf(full, sizeof full, "%s/%s", roots[im->root].dir, im->rel);
    uint8_t *rgba = NULL;
    int w = 0, h = 0;
    if (png_read_rgba(full, &rgba, &w, &h) != 0) {
        fprintf(stderr, "[hd] cannot read %s\n", full);
        return;
    }
    im->rgba = rgba; /* the decoder's buffer, not a second copy */
    im->w = w;
    im->h = h;
    load_decodes++;
    if (roots[im->root].pending > 0) roots[im->root].pending--;
    note_scale(w, im->logical_w);
    if (roots[im->root].pending == 0) {
        /* Every file in this folder has been decoded: rewrite the cache with pixels. */
        int n = 0;
        for (int i = 0; i < nimg; i++) if (imgs[i].root == im->root) n++;
        HdFile *files = (HdFile *)calloc((size_t)n, sizeof *files);
        if (!files) return;
        int k = 0;
        for (int i = 0; i < nimg; i++) if (imgs[i].root == im->root) {
            files[k].rel = imgs[i].rel;
            files[k].mtime = imgs[i].mtime;
            files[k].fsize = imgs[i].fsize;
            files[k].kind = imgs[i].kind;
            files[k].a = imgs[i].a;
            files[k].b = imgs[i].b;
            files[k].logical = imgs[i].logical_w;
            files[k].w = imgs[i].w;
            files[k].h = imgs[i].h;
            k++;
        }
        qsort(files, (size_t)n, sizeof *files, file_cmp);
        cache_write(im->root, files, n, 1);
        free(files);
    }
}

static int push_file(HdFile **files, int *n, int *cap, const char *rel, uint64_t mtime, uint32_t fsize)
{
    int kind, a, b, logical;
    if (!parse_key(rel, &kind, &a, &b, &logical)) return 0;
    if (*n >= *cap) {
        int nc = *cap ? *cap * 2 : 64;
        HdFile *p = (HdFile *)realloc(*files, (size_t)nc * sizeof **files);
        if (!p) return 0;
        *files = p;
        *cap = nc;
    }
    HdFile *e = &(*files)[*n];
    memset(e, 0, sizeof *e);
    e->rel = strdup(rel);
    if (!e->rel) return 0;
    e->mtime = mtime;
    e->fsize = fsize;
    e->kind = kind;
    e->a = a;
    e->b = b;
    e->logical = logical;
    (*n)++;
    return 1;
}

#ifdef _WIN32
static uint64_t filetime_u64(const FILETIME *ft)
{
    return ((uint64_t)ft->dwHighDateTime << 32) | ft->dwLowDateTime;
}
static void walk_win(const char *root, const char *rel, HdFile **files, int *n, int *cap)
{
    char spec[1024], dir[1024];
    if (rel[0]) snprintf(dir, sizeof dir, "%s/%s", root, rel);
    else snprintf(dir, sizeof dir, "%s", root);
    snprintf(spec, sizeof spec, "%s/*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(spec, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.') continue;
        char child[1024];
        if (rel[0]) snprintf(child, sizeof child, "%s/%s", rel, fd.cFileName);
        else snprintf(child, sizeof child, "%s", fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) walk_win(root, child, files, n, cap);
        else {
            uint64_t sz = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            if (sz > 0xffffffffu) continue;
            push_file(files, n, cap, child, filetime_u64(&fd.ftLastWriteTime), (uint32_t)sz);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
#else
static void walk_posix(const char *root, const char *rel, HdFile **files, int *n, int *cap)
{
    char path[1024];
    if (rel[0]) snprintf(path, sizeof path, "%s/%s", root, rel);
    else snprintf(path, sizeof path, "%s", root);
    DIR *d = opendir(path);
    if (!d) return;
    int dfd = dirfd(d);
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        struct stat st;
        if (fstatat(dfd, e->d_name, &st, 0) != 0) continue;
        char child[1024];
        if (rel[0]) snprintf(child, sizeof child, "%s/%s", rel, e->d_name);
        else snprintf(child, sizeof child, "%s", e->d_name);
        if (S_ISDIR(st.st_mode)) walk_posix(root, child, files, n, cap);
        else if (S_ISREG(st.st_mode)) {
            uint64_t mt = (uint64_t)st.st_mtim.tv_sec * 1000000000ull + (uint64_t)st.st_mtim.tv_nsec;
            if (st.st_size < 0 || (uint64_t)st.st_size > 0xffffffffu) continue;
            push_file(files, n, cap, child, mt, (uint32_t)st.st_size);
        }
    }
    closedir(d);
}
#endif

int hd_load(const char *dir)
{
    load_decodes = 0;
    load_cache = 0;
    if (!dir || !dir[0]) return 0;
    struct stat st;
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;
    if (nroots >= HD_MAX_ROOT) return 0;
    double t0 = load_ms();
    int root = nroots++;
    roots[root].dir = strdup(dir);
    roots[root].pending = 0;
    roots[root].fp = 0;
    if (!roots[root].dir) { nroots--; return 0; }

    HdFile *files = NULL;
    int n = 0, cap = 0;
#ifdef _WIN32
    walk_win(dir, "", &files, &n, &cap);
#else
    walk_posix(dir, "", &files, &n, &cap);
#endif
    if (n > 1) qsort(files, (size_t)n, sizeof *files, file_cmp);
    roots[root].fp = fingerprint(files, n);

    int before = nimg;
    uint8_t **cached_px = NULL;
    int cached = n > 0 ? cache_read(root, files, n, &cached_px) : -1;
    int from_pixels = cached == 1;
    if (from_pixels) load_cache = 1;
    int peek_ok = cached >= 0 && n > 0;
    if (cached < 0) {
        peek_ok = n > 0;
        for (int i = 0; i < n; i++) {
            char full[1024];
            snprintf(full, sizeof full, "%s/%s", dir, files[i].rel);
            int w = 0, h = 0;
            if (png_peek_size(full, &w, &h) != 0) { peek_ok = 0; continue; }
            files[i].w = w;
            files[i].h = h;
        }
    }
    for (int i = 0; i < n; i++) {
        if (files[i].w <= 0 || files[i].h <= 0) continue;
        index_file(root, &files[i], cached_px ? cached_px[i] : NULL);
        if (cached_px) cached_px[i] = NULL; /* adopted */
    }
    free(cached_px);
    if (cached < 0 && peek_ok) cache_write(root, files, n, 0);
    int added = nimg - before;
    for (int i = 0; i < n; i++) free(files[i].rel);
    free(files);
    if (added > 0 || from_pixels) {
        int ms = (int)(load_ms() - t0);
        if (ms < 0) ms = 0;
        fprintf(stderr, "[hd] %d replacement%s from %s (scale %dx) in %d ms%s\n",
                added > 0 ? added : n, added == 1 ? "" : "s", dir, scale, ms,
                from_pixels ? " (cache)" : "");
    }
    return added > 0 ? added : (from_pixels ? n : 0);
}

void hd_begin(void)
{
    nnote = 0;
    clip_x0 = clip_y0 = clip_x1 = clip_y1 = 0;
}

void hd_set_clip(int x0, int y0, int x1, int y1)
{
    clip_x0 = x0;
    clip_y0 = y0;
    clip_x1 = x1;
    clip_y1 = y1;
}

void hd_bind_indexed(const uint8_t *fb, int w, int h)
{
    bound_ix = fb;
    bound_ix_w = w;
    bound_ix_h = h;
}

/* Tiles, sprites and strips live in the playfield.  The stone frame
 * (HD_SCREEN) and a claim-only box (kind 0) do not. */
static int playfield_kind(int kind)
{
    switch (kind) {
    case HD_TILE: case HD_DCHR: case HD_HERO: case HD_ENEMY:
    case HD_TOWN_TILE: case HD_TOWN_NPC: case HD_TOWN_HERO: case HD_TOWN_STRIP:
    case HD_MOUTH: case HD_ENCNT: case HD_EXTRA:
        return 1;
    default:
        return 0;
    }
}

/* xx/yy are output pixels.  scale is output pixels per source pixel. */
static int output_inside(int xx, int yy, int scale)
{
    if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0 || scale < 1) return 1;
    int x0 = clip_x0 * scale, y0 = clip_y0 * scale;
    int x1 = clip_x1 * scale, y1 = clip_y1 * scale;
    return xx >= x0 && yy >= y0 && xx < x1 && yy < y1;
}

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
    n->verify = 0;
}

void hd_note_drawn(int kind, int a, int b, int x, int y, const uint8_t *mask, const uint8_t *src,
                   double fx, double fy, int sprite)
{
    int before = nnote;
    hd_note_frac(kind, a, b, x, y, 8, 8, mask, fx, fy, sprite);
    if (nnote == before || !src) return;
    notes[nnote - 1].verify = 1;
    memcpy(notes[nnote - 1].src, src, 64);
}

/* Front-most verified note at this source pixel.  1 when the indexed frame
 * no longer holds the colour that blit wrote, so nothing from the HD list
 * (including a tile under a sprite the dialog has since covered) may paint. */
static uint16_t *build_cover(int w, int h)
{
    if (!bound_ix || bound_ix_w != w || bound_ix_h != h || w < 1 || h < 1) return NULL;
    int any = 0;
    for (int i = 0; i < nnote; i++) if (notes[i].verify) { any = 1; break; }
    if (!any) return NULL;
    size_t n = (size_t)w * (size_t)h;
    if (cover_cap < n) {
        uint16_t *p = (uint16_t *)realloc(cover, n * sizeof *cover);
        if (!p) return NULL;
        cover = p;
        cover_cap = n;
    }
    memset(cover, 0, n * sizeof *cover);
    for (int ni = 0; ni < nnote; ni++) {
        const HdNote *note = &notes[ni];
        if (!note->verify) continue;
        for (int sy = 0; sy < note->h && sy < 8; sy++) {
            int fy = note->y + sy;
            if (fy < 0 || fy >= h) continue;
            for (int sx = 0; sx < note->w && sx < 8; sx++) {
                int fx = note->x + sx;
                if (fx < 0 || fx >= w) continue;
                if (note->use_mask && !note->mask[sy * 8 + sx]) continue;
                cover[(size_t)fy * (size_t)w + fx] = (uint16_t)(ni + 1);
            }
        }
    }
    return cover;
}

static int drawn_over(const uint16_t *cov, int w, int fx, int fy)
{
    if (!cov || !bound_ix) return 0;
    unsigned top = cov[(size_t)fy * (size_t)w + fx];
    if (!top) return 0;
    const HdNote *t = &notes[top - 1];
    int tsx = fx - t->x, tsy = fy - t->y;
    if (tsx < 0 || tsy < 0 || tsx >= 8 || tsy >= 8) return 0;
    return bound_ix[(size_t)fy * (size_t)bound_ix_w + fx] != t->src[tsy * 8 + tsx];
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
    const uint16_t *cov = build_cover(w, h);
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
        if (n->img >= 0) ensure(&imgs[n->img]);
        const HdImg *im = (n->img >= 0 && imgs[n->img].rgba) ? &imgs[n->img] : NULL;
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
                /* A shop, dialog or dissolve drew over this cell.  The PNG
                 * only replaces pixels this frame still shows as that blit. */
                if (drawn_over(cov, w, fx, fy)) continue;
                for (int dy = 0; dy < s; dy++) {
                    int yy = fy * s + dy + oys;
                    if (yy < 0 || yy >= dh) continue;
                    for (int dx = 0; dx < s; dx++) {
                        int xx = fx * s + dx + oxs;
                        if (xx < 0 || xx >= dw) continue;
                        /* The fractional shift can land a cell that was drawn
                         * inside the window onto the stone frame.  Clip after
                         * the shift, not before. */
                        if (playfield_kind(n->kind) && !output_inside(xx, yy, s)) continue;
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
                                /* the extra slide must not carry a sprite onto the stone frame */
                                if (!output_inside(xd, yd, scale)) continue;
                                size_t di = (size_t)yd * w + xd;
                                memcpy(nudge_buf + di * 3, src + ((size_t)ys * w + xs) * 3, 3);
                                wrote[di] = 1;
                            } else {
                                /* the trailing sliver: pixels the sprite left that nothing else covered */
                                if (xs < 0 || ys < 0 || xs >= w || ys >= h) continue;
                                if (!output_inside(xs, ys, scale)) continue;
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
