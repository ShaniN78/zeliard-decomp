#define _POSIX_C_SOURCE 200809L
#include "png.h"
#define MINIZ_NO_STDIO
#include "third_party/miniz/miniz.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#endif

static uint32_t crc_table[256];
static void crc_init(void)
{
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[n] = c;
    }
}
static uint32_t crc32b(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static int chunk(FILE *f, const char *type, const uint8_t *data, size_t len)
{
    uint8_t hdr[8];
    put32(hdr, (uint32_t)len);
    memcpy(hdr + 4, type, 4);
    uint8_t *tmp = malloc(len + 4);
    if (!tmp) return -1;
    memcpy(tmp, type, 4);
    if (len) memcpy(tmp + 4, data, len);
    uint32_t crc = crc32b(tmp, len + 4);
    free(tmp);
    uint8_t c[4]; put32(c, crc);
    return fwrite(hdr, 1, 8, f) != 8 || (len && fwrite(data, 1, len, f) != len) || fwrite(c, 1, 4, f) != 4;
}

static int png_write(const char *path, const uint8_t *px, int w, int h, int ch, int ctype)
{
    static int init = 0;
    if (!init) { crc_init(); init = 1; }
    size_t stride = (size_t)w * (size_t)ch + 1;
    size_t rawlen = stride * (size_t)h;
    uint8_t *raw = malloc(rawlen);
    if (!raw) return -1;
    for (int y = 0; y < h; y++) {
        raw[y * stride] = 0;                             /* filter: none */
        memcpy(raw + y * stride + 1, px + (size_t)y * w * ch, (size_t)w * ch);
    }
    /* zlib stream with stored blocks of <= 65535 bytes */
    size_t nblocks = (rawlen + 65534) / 65535;
    size_t zlen = 2 + rawlen + nblocks * 5 + 4;
    uint8_t *z = malloc(zlen);
    if (!z) { free(raw); return -1; }
    size_t zp = 0;
    z[zp++] = 0x78; z[zp++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < rawlen; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t off = 0; off < rawlen || nblocks == 0; ) {
        size_t n = rawlen - off; if (n > 65535) n = 65535;
        int last = off + n >= rawlen;
        z[zp++] = (uint8_t)last;
        z[zp++] = n & 0xFF; z[zp++] = n >> 8;
        z[zp++] = ~n & 0xFF; z[zp++] = (~n >> 8) & 0xFF;
        memcpy(z + zp, raw + off, n); zp += n; off += n;
        if (last) break;
    }
    put32(z + zp, (b << 16) | a); zp += 4;
    free(raw);

    FILE *f = fopen(path, "wb");
    if (!f) { free(z); return -1; }
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    put32(ihdr, (uint32_t)w); put32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = (uint8_t)ctype; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    int err = chunk(f, "IHDR", ihdr, 13) || chunk(f, "IDAT", z, zp) || chunk(f, "IEND", NULL, 0);
    free(z);
    fclose(f);
    return err ? -1 : 0;
}

int png_write_rgb(const char *path, const uint8_t *rgb, int w, int h)
{
    return png_write(path, rgb, w, h, 3, 2);
}

int png_write_rgba(const char *path, const uint8_t *rgba, int w, int h)
{
    return png_write(path, rgba, w, h, 4, 6);
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

/* One sequential read of the whole file.  Windows asks the cache for a
 * sequential scan; POSIX uses a single read on the fd. */
static uint8_t *read_whole(const char *path, size_t *out_n)
{
#ifdef _WIN32
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 8 || sz.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(h);
        return NULL;
    }
    size_t n = (size_t)sz.QuadPart;
    uint8_t *buf = (uint8_t *)malloc(n);
    if (!buf) { CloseHandle(h); return NULL; }
    size_t got = 0;
    while (got < n) {
        DWORD chunk = (DWORD)((n - got) > (1u << 20) ? (1u << 20) : (n - got));
        DWORD r = 0;
        if (!ReadFile(h, buf + got, chunk, &r, NULL) || r == 0) { free(buf); CloseHandle(h); return NULL; }
        got += r;
    }
    CloseHandle(h);
    *out_n = n;
    return buf;
#else
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 8 || st.st_size > 64 * 1024 * 1024) { close(fd); return NULL; }
    size_t n = (size_t)st.st_size;
    uint8_t *buf = (uint8_t *)malloc(n);
    if (!buf) { close(fd); return NULL; }
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, buf + got, n - got);
        if (r <= 0) { free(buf); close(fd); return NULL; }
        got += (size_t)r;
    }
    close(fd);
    *out_n = n;
    return buf;
#endif
}

int png_peek_size(const char *path, int *width, int *height)
{
    if (width) *width = 0;
    if (height) *height = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t b[24];
    size_t n = fread(b, 1, 24, f);
    fclose(f);
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (n != 24 || memcmp(b, sig, 8) != 0 || memcmp(b + 12, "IHDR", 4) != 0) return -1;
    int w = (int)be32(b + 16), h = (int)be32(b + 20);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
    if (width) *width = w;
    if (height) *height = h;
    return 0;
}

int png_read_rgba(const char *path, uint8_t **rgba, int *width, int *height)
{
    if (rgba) *rgba = NULL;
    if (width) *width = 0;
    if (height) *height = 0;
    size_t sz = 0;
    uint8_t *file = read_whole(path, &sz);
    if (!file) return -1;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(file, sig, 8) != 0) { free(file); return -1; }

    int w = 0, h = 0, depth = 0, ctype = -1, interlace = 0;
    uint8_t plte[256 * 3], trns[256];
    int nplte = 0, ntrns = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0, idat_cap = 0;
    size_t p = 8;
    int ok = 0;
    while (p + 12 <= (size_t)sz) {
        uint32_t len = be32(file + p);
        char type[5] = { (char)file[p + 4], (char)file[p + 5], (char)file[p + 6], (char)file[p + 7], 0 };
        if (p + 12 + len > (size_t)sz) break;
        const uint8_t *data = file + p + 8;
        if (!strcmp(type, "IHDR") && len >= 13) {
            w = (int)be32(data);
            h = (int)be32(data + 4);
            depth = data[8];
            ctype = data[9];
            interlace = data[12];
        } else if (!strcmp(type, "PLTE")) {
            nplte = (int)(len / 3);
            if (nplte > 256) nplte = 256;
            memcpy(plte, data, (size_t)nplte * 3);
        } else if (!strcmp(type, "tRNS")) {
            ntrns = len > 256 ? 256 : (int)len;
            memcpy(trns, data, (size_t)ntrns);
        } else if (!strcmp(type, "IDAT")) {
            if (idat_len + len > idat_cap) {
                size_t nc = idat_cap ? idat_cap * 2 : 4096;
                while (nc < idat_len + len) nc *= 2;
                uint8_t *n = (uint8_t *)realloc(idat, nc);
                if (!n) { free(idat); free(file); return -1; }
                idat = n;
                idat_cap = nc;
            }
            memcpy(idat + idat_len, data, len);
            idat_len += len;
        } else if (!strcmp(type, "IEND")) { ok = 1; break; }
        p += 12 + len;
    }
    free(file);
    if (!ok || w <= 0 || h <= 0 || w > 4096 || h > 4096 || depth != 8 || interlace || !idat) {
        free(idat);
        return -1;
    }
    int bpp = ctype == 6 ? 4 : ctype == 2 ? 3 : (ctype == 0 || ctype == 3) ? 1 : 0;
    if (!bpp) { free(idat); return -1; }
    size_t stride = (size_t)w * (size_t)bpp + 1;
    size_t rawlen = stride * (size_t)h;
    uint8_t *raw = (uint8_t *)malloc(rawlen ? rawlen : 1);
    if (!raw) { free(idat); return -1; }
    mz_ulong dest = (mz_ulong)rawlen;
    int z = mz_uncompress(raw, &dest, idat, (mz_ulong)idat_len);
    free(idat);
    if (z != MZ_OK || dest != rawlen) { free(raw); return -1; }

    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * stride;
        uint8_t *prev = y ? raw + (size_t)(y - 1) * stride : NULL;
        uint8_t *x = row + 1;
        int filter = row[0];
        int n = w * bpp;
        if (filter == 0) continue;
        if (filter == 1) {
            for (int i = 0; i < n; i++) x[i] = (uint8_t)(x[i] + (i >= bpp ? x[i - bpp] : 0));
        } else if (filter == 2) {
            for (int i = 0; i < n; i++) x[i] = (uint8_t)(x[i] + (prev ? prev[1 + i] : 0));
        } else if (filter == 3) {
            for (int i = 0; i < n; i++) {
                int a = i >= bpp ? x[i - bpp] : 0;
                int b = prev ? prev[1 + i] : 0;
                x[i] = (uint8_t)(x[i] + (a + b) / 2);
            }
        } else if (filter == 4) {
            for (int i = 0; i < n; i++) {
                int a = i >= bpp ? x[i - bpp] : 0;
                int b = prev ? prev[1 + i] : 0;
                int c = (prev && i >= bpp) ? prev[1 + i - bpp] : 0;
                x[i] = (uint8_t)(x[i] + paeth(a, b, c));
            }
        } else { free(raw); return -1; }
    }

    uint8_t *out = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!out) { free(raw); return -1; }
    for (int y = 0; y < h; y++) {
        uint8_t *x = raw + (size_t)y * stride + 1;
        uint8_t *d = out + ((size_t)y * w) * 4;
        for (int i = 0; i < w; i++, d += 4) {
            if (ctype == 6) { d[0] = x[0]; d[1] = x[1]; d[2] = x[2]; d[3] = x[3]; x += 4; }
            else if (ctype == 2) { d[0] = x[0]; d[1] = x[1]; d[2] = x[2]; d[3] = 255; x += 3; }
            else if (ctype == 0) { d[0] = d[1] = d[2] = x[0]; d[3] = 255; x++; }
            else {
                int ix = x[0];
                x++;
                if (ix < nplte) { d[0] = plte[ix * 3]; d[1] = plte[ix * 3 + 1]; d[2] = plte[ix * 3 + 2]; }
                else d[0] = d[1] = d[2] = 0;
                d[3] = ix < ntrns ? trns[ix] : 255;
            }
        }
    }
    free(raw);
    if (rgba) *rgba = out; else free(out);
    if (width) *width = w;
    if (height) *height = h;
    return 0;
}
