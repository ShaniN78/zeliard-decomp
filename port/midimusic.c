/* midimusic.c — blob A interpreter, Standard MIDI read/write, GM map.
 * The tick rules are MSCMT.DRV as documented in docs/MUSIC.md §5 and as
 * tools/msd2mid.py simulates them. Timing uses the same tempo accumulator
 * as port/msd.c so a quarter note lasts the same number of milliseconds. */
#include "midimusic.h"
#include "msd.h"
#include "sar.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define MUS_MKDIR(d) _mkdir(d)
#else
#include <sys/stat.h>
#define MUS_MKDIR(d) mkdir((d), 0777)
#endif

/* tools/msd2mid.py MT32_TO_GM, the usual MT-32 preset to GM approximation. */
static const uint8_t MT32_GM[128] = {
    0,1,0,2,4,4,5,3,16,17,18,16,19,19,19,21,6,6,6,7,7,7,8,8,62,63,62,63,38,39,38,39,
    88,90,52,92,97,99,98,85,100,101,68,89,87,91,95,80,48,48,49,45,40,40,42,42,43,46,46,24,25,27,27,
    104,32,32,33,33,36,36,35,35,73,73,72,72,74,75,64,65,66,67,71,71,68,69,70,22,56,56,57,57,60,60,58,61,61,
    11,11,12,88,9,14,13,12,107,111,77,78,78,76,76,47,117,118,119,118,116,116,119,115,112,55,124,123,0,12,0
};

static const char *const SONGS[MUS_SONGS] = {
    "mgt1", "ugm1", "mgt2", "ugm2",
    "mus1", "mus2", "mus3", "mus4", "mus5", "mus6", "mus7", "mus8",
    "mbos", "mmao", "zopn", "zend", "mfan"
};
static const int SONG_ARC[MUS_SONGS] = { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 2 };
static const int SONG_IDX[MUS_SONGS] = { 46, 48, 47, 49, 85, 86, 87, 88, 89, 90, 91, 92, 93, 95, 39, 38, 94 };

int mus_engine_by_name(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s, "opl") || !strcmp(s, "adlib")) return MUS_OPL;
    if (!strcmp(s, "midi")) return MUS_MIDI;
    if (!strcmp(s, "midi-native") || !strcmp(s, "native")) return MUS_NATIVE;
    return -1;
}
const char *mus_engine_name(int e)
{
    return e == MUS_MIDI ? "midi" : e == MUS_NATIVE ? "midi-native" : "opl";
}

int gm_song_index(const char *name)
{
    if (!name) return -1;
    for (int i = 0; i < MUS_SONGS; i++) if (!strcmp(SONGS[i], name)) return i;
    return -1;
}

void gm_map_init(GmMap *m)
{
    memset(m, 0, sizeof *m);
    memcpy(m->mt32, MT32_GM, 128);
    for (int s = 0; s < MUS_SONGS; s++)
        for (int c = 0; c < 10; c++) m->song[s][c] = -1;
    for (int i = 0; i < 128; i++) m->opl[i] = -1;
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

int gm_map_load(GmMap *m, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char a[32], b[32], c[32];
        int n = sscanf(s, "%31s %31s %31s", a, b, c);
        if (n >= 3 && !strcmp(a, "mt32")) {
            int p = atoi(b), g = atoi(c);
            if (p >= 0 && p < 128 && g >= 0 && g < 128) m->mt32[p] = (uint8_t)g;
        } else if (n >= 3 && !strcmp(a, "opl")) {
            int p = atoi(b), g = atoi(c);
            if (p >= 0 && p < 128 && g >= 0 && g < 128) m->opl[p] = (int16_t)g;
        } else if (n >= 3 && !strcmp(a, "song")) {
            int si = gm_song_index(b);
            if (si < 0) continue;
            int ch, g;
            if (!strcmp(c, "rhythm")) { ch = 9; char d[32]; if (sscanf(s, "%*s %*s %*s %31s", d) != 1) continue; g = atoi(d); }
            else {
                ch = atoi(c);
                char d[32];
                if (sscanf(s, "%*s %*s %*s %31s", d) != 1) continue;
                g = atoi(d);
            }
            if (ch >= 0 && ch < 10 && g >= 0 && g < 128) m->song[si][ch] = (int16_t)g;
        }
    }
    fclose(f);
    return 0;
}

static int song_override(const GmMap *m, const char *song, int ch)
{
    int si;
    if (!m || !song || ch < 0 || ch > 9) return -1;
    si = gm_song_index(song);
    if (si < 0) return -1;
    return m->song[si][ch];
}

int gm_mt32_program(const GmMap *m, const char *song, int ch, int mt32)
{
    int o = song_override(m, song, ch);
    if (o >= 0) return o;
    if (ch == 9) return 0;
    if (mt32 < 0) mt32 = 0;
    if (mt32 > 127) mt32 = 127;
    return m ? m->mt32[mt32] : MT32_GM[mt32];
}

int gm_program_for_opl(const uint8_t *patch, int mean_pitch)
{
    /* tools/msd2mid.py gm_program_for_patch */
    if (!patch) return 80;
    int sustaining = (patch[7] & 0x20) != 0;
    int sustain_level = patch[13] >> 4;
    int additive = patch[14] & 1;
    int low = mean_pitch < 48;
    if (sustaining && sustain_level <= 4) {
        if (low) return additive ? 39 : 38;
        return additive ? 80 : 81;
    }
    if (low) return additive ? 33 : 34;
    return additive ? 4 : 5;
}

int gm_opl_program(const GmMap *m, const char *song, int ch, int patch,
                   const uint8_t *patch15, int mean_pitch)
{
    int o = song_override(m, song, ch == 6 ? 9 : ch);
    if (o >= 0) return o;
    if (m && patch >= 0 && patch < 128 && m->opl[patch] >= 0) return m->opl[patch];
    return gm_program_for_opl(patch15, mean_pitch);
}

/* --------------------------------------------------------------- blob A */
static uint16_t ru16(const uint8_t *b, size_t n, unsigned o)
{
    if (o + 1 >= n) return 0;
    return (uint16_t)(b[o] | b[o + 1] << 8);
}

int mt_valid(const uint8_t *a, size_t n)
{
    unsigned nt, dt, body = 0;
    if (!a || n < 0x40) return 0;
    nt = ru16(a, n, 0);
    dt = ru16(a, n, 2);
    if (nt < 0x1F || dt < 0x1F || nt >= n || dt >= n) return 0;
    for (int i = 0; i < MUS_CHANS; i++) {
        unsigned off = ru16(a, n, 5 + 3 * i);
        if (off >= n) return 0;
        if (off >= 0x1F) body++;
    }
    return body > 0;
}

static void emit(MtPlayer *p, int status, int d1, int d2)
{
    if (p->silent || p->music_off || p->paused || !p->midi) return;
    p->midi(p->midi_u, (uint8_t)status, (uint8_t)d1, (uint8_t)d2);
}

static void chan_all_off(MtPlayer *p, MtChan *c)
{
    for (int i = 0; i < c->ns; i++) emit(p, 0x80 | c->midi_ch, c->sound[i], 0);
    c->ns = 0;
    c->cur = -1;
}

static void sound_add(MtChan *c, int note)
{
    for (int i = 0; i < c->ns; i++) if (c->sound[i] == note) return;
    if (c->ns < 8) c->sound[c->ns++] = (uint8_t)note;
}

static void sound_del(MtChan *c, int note)
{
    for (int i = 0; i < c->ns; i++) if (c->sound[i] == note) {
        c->sound[i] = c->sound[--c->ns];
        return;
    }
}

static int fetch8(MtPlayer *p, MtChan *c, uint8_t *o)
{
    if (c->pos >= p->len) { c->ended = 1; return -1; }
    *o = p->b[c->pos++];
    return 0;
}
static int fetch16(MtPlayer *p, MtChan *c, uint16_t *o)
{
    uint8_t a, b;
    if (fetch8(p, c, &a) || fetch8(p, c, &b)) return -1;
    *o = (uint16_t)(a | b << 8);
    return 0;
}

static void chan_tick(MtPlayer *p, MtChan *c)
{
    uint8_t b;
    if (c->ended) return;
    c->gate_rem -= 1;
    if (c->gate_rem == 0) chan_all_off(p, c);
    c->remaining -= 1;
    if (c->remaining != 0) return;
    for (int guard = 0; guard < 10000; guard++) {
        if (fetch8(p, c, &b)) return;
        if (b < 0x80) {
            int di = b >> 4, ni = b & 0x0F;
            int note, dur, gate;
            if (c->notetab < 0 || c->durtab < 0) { c->ended = 1; return; }
            if ((unsigned)c->notetab + 16 > p->len || (unsigned)c->durtab + 16 > p->len) { c->ended = 1; return; }
            note = p->b[c->notetab + ni];
            dur = p->b[c->durtab + 2 * di];
            gate = p->b[c->durtab + 2 * di + 1];
            c->remaining = dur;
            if (note == 0x80) chan_all_off(p, c);
            else if (note == 0xFF) {
                uint8_t l, m;
                if (fetch8(p, c, &l) || fetch8(p, c, &m)) return;
                emit(p, 0xE0 | c->midi_ch, l, m);
            } else if (note < 128) {
                c->gate_rem = gate;
                if (note != c->cur) {
                    int was = 0;
                    for (int i = 0; i < c->ns; i++) if (c->sound[i] == note) was = 1;
                    c->cur = note;
                    if (was) { emit(p, 0x80 | c->midi_ch, note, 0); sound_del(c, note); }
                    emit(p, 0x90 | c->midi_ch, note, c->vel ? c->vel : 1);
                    sound_add(c, note);
                }
            }
            if (c->remaining != 0) return;
            continue;
        }
        if (b < 0xC0) {
            c->pan = (uint8_t)((b & 0x3F) * 2);
            emit(p, 0xB0 | c->midi_ch, 10, c->pan);
        } else if (b == 0xE0) {
            uint8_t t;
            if (fetch8(p, c, &t)) return;
            p->tempo = (uint8_t)~t;
        } else if (b == 0xE1) {
            uint8_t l, m;
            if (fetch8(p, c, &l) || fetch8(p, c, &m)) return;
            emit(p, 0xE0 | c->midi_ch, l, m);
        } else if (b == 0xE2) {
            uint8_t v;
            if (fetch8(p, c, &v)) return;
            c->vel = v;
        } else if (b == 0xE5) {
            uint8_t v;
            if (fetch8(p, c, &v)) return;
            c->volume = v;
            emit(p, 0xB0 | c->midi_ch, 7, v);
        } else if (b == 0xE6) {
            uint8_t v;
            int gm;
            if (fetch8(p, c, &v)) return;
            c->program = v;
            gm = gm_mt32_program(p->gm, p->song, c->midi_ch, v);
            emit(p, 0xC0 | c->midi_ch, gm, 0);
        } else if (b == 0xE7) {
            uint8_t v;
            if (fetch8(p, c, &v)) return;
            c->midi_ch = (uint8_t)((v - 1) & 0x0F);
        } else if (b == 0xE9) {
            uint8_t n;
            if (fetch8(p, c, &n)) return;
            c->notetab = p->note_tables + 16 * n;
        } else if (b == 0xF0) {
            uint8_t n;
            if (fetch8(p, c, &n)) return;
            c->durtab = p->dur_tables + 16 * n;
        } else if (b == 0xF1) {
            uint8_t i;
            if (fetch8(p, c, &i)) return;
            if (i < 5) p->sync[i] = (uint8_t)(p->sync[i] + 1);
        } else if (b == 0xF5) {
            uint8_t i, v;
            if (fetch8(p, c, &i) || fetch8(p, c, &v)) return;
            c->counter[i & 3] = v;
        } else if (b == 0xF6) {
            uint8_t i;
            uint16_t a;
            if (fetch8(p, c, &i) || fetch16(p, c, &a)) return;
            c->counter[i & 3] = (uint8_t)(c->counter[i & 3] - 1);
            if (c->counter[i & 3] != 0) c->pos = a;
        } else if (b == 0xFB) {
            uint16_t a;
            if (fetch16(p, c, &a)) return;
            c->pos = a;
        } else if (b == 0xFF) {
            c->ended = 1;
            chan_all_off(p, c);
            return;
        }
        /* everything else is a one-byte nop, as MSCMT does */
    }
    c->ended = 1;
}

static int all_ended(const MtPlayer *p)
{
    for (int i = 0; i < MUS_CHANS; i++) if (!p->ch[i].ended) return 0;
    return 1;
}

static void finish_if_ended(MtPlayer *p)
{
    if (all_ended(p) && !p->stopped) {
        p->stopped = 0x3F;
        for (int i = 0; i < MUS_CHANS; i++) chan_all_off(p, &p->ch[i]);
    }
}

void mt_init(MtPlayer *p) { memset(p, 0, sizeof *p); }

void mt_score_tick(MtPlayer *p)
{
    if (p->stopped) return;
    for (int i = 0; i < MUS_CHANS; i++) chan_tick(p, &p->ch[i]);
    p->score_ticks++;
    finish_if_ended(p);
}

void mt_driver_tick(MtPlayer *p)
{
    unsigned s;
    if (p->stopped || p->paused) return;
    if (p->sync[3]) {
        if (--p->fade_wait == 0) {
            p->fade_wait = p->sync[3];
            if ((unsigned)p->sync[4] + 4 > 0xFF) {
                p->sync[3] = 0;
                p->stopped = 0xFF;
                p->sync[4] = 0xFF;
                for (int i = 0; i < MUS_CHANS; i++) chan_all_off(p, &p->ch[i]);
                return;
            }
            p->sync[4] = (uint8_t)(p->sync[4] + 4);
        }
    }
    s = (unsigned)p->tempo_acc + p->tempo;
    p->tempo_acc = (uint8_t)s;
    if (s <= 0xFF) mt_score_tick(p);
}

static void resend(MtPlayer *p)
{
    uint8_t was = p->music_off;
    uint8_t ps = p->paused;
    p->music_off = 0;
    p->paused = 0;
    for (int i = 0; i < MUS_CHANS; i++) {
        MtChan *c = &p->ch[i];
        for (int n = 0; n < c->ns; n++)
            emit(p, 0x90 | c->midi_ch, c->sound[n], c->vel ? c->vel : 1);
    }
    p->music_off = was;
    p->paused = ps;
}

void mt_stop(MtPlayer *p)
{
    uint8_t sil = p->silent, off = p->music_off, ps = p->paused;
    p->silent = 0; p->music_off = 0; p->paused = 0;
    for (int i = 0; i < MUS_CHANS; i++) chan_all_off(p, &p->ch[i]);
    for (int ch = 0; ch < 16; ch++) emit(p, 0xB0 | ch, 123, 0);
    p->silent = sil; p->music_off = off; p->paused = ps;
    p->stopped = 0xFF;
}

void mt_pause(MtPlayer *p, int on)
{
    if (on) {
        p->paused = 0xFF;
        uint8_t ps = 0;
        uint8_t saved = p->paused;
        p->paused = 0;
        for (int i = 0; i < MUS_CHANS; i++) {
            MtChan *c = &p->ch[i];
            for (int n = 0; n < c->ns; n++) emit(p, 0x80 | c->midi_ch, c->sound[n], 0);
        }
        p->paused = saved;
        (void)ps;
    } else {
        p->paused = 0;
        resend(p);
    }
}

void mt_enable(MtPlayer *p, int on)
{
    if (!on) {
        p->music_off = 0xFF;
        uint8_t saved = p->music_off;
        p->music_off = 0;
        for (int i = 0; i < MUS_CHANS; i++) {
            MtChan *c = &p->ch[i];
            for (int n = 0; n < c->ns; n++) emit(p, 0x80 | c->midi_ch, c->sound[n], 0);
        }
        p->music_off = saved;
        return;
    }
    p->music_off = 0;
    resend(p);
}

int mt_start(MtPlayer *p, const uint8_t *blob, size_t len, const GmMap *gm, const char *song)
{
    MusMidiFn fn = p->midi;
    void *u = p->midi_u;
    if (!mt_valid(blob, len)) return -1;
    memset(p, 0, sizeof *p);
    p->midi = fn;
    p->midi_u = u;
    p->b = blob;
    p->len = len;
    p->gm = gm;
    p->note_tables = ru16(blob, len, 0);
    p->dur_tables = ru16(blob, len, 2);
    p->tempo = 0x7F;
    p->fade_wait = 1;
    if (song) snprintf(p->song, sizeof p->song, "%s", song);
    for (int i = 0; i < MUS_CHANS; i++) {
        MtChan *c = &p->ch[i];
        c->idx = i;
        c->midi_ch = (uint8_t)(blob[4 + 3 * i] & 0x0F);
        c->pos = ru16(blob, len, 5 + 3 * i);
        c->remaining = 1;
        c->gate_rem = 1;
        c->cur = -1;
        c->vel = 0x40;
        c->volume = 0x7F;
        c->pan = 0x40;
        c->program = -1;
        c->notetab = c->durtab = -1;
        emit(p, 0xB0 | c->midi_ch, 10, 0x40);
        emit(p, 0xB0 | c->midi_ch, 11, 0x7F);
        emit(p, 0xB0 | c->midi_ch, 7, 0x7F);
        emit(p, 0xE0 | c->midi_ch, 0, 0x40);
        if (c->midi_ch == 9) emit(p, 0xC0 | 9, 0, 0);
    }
    return 0;
}

int mt_state(const MtPlayer *p, int32_t *out, int max)
{
    int n = 0;
#define PUT(v) do { if (n < max) out[n] = (int32_t)(v); n++; } while (0)
    PUT(p->tempo);
    for (int i = 0; i < 5; i++) PUT(p->sync[i]);
    for (int i = 0; i < MUS_CHANS; i++) {
        const MtChan *c = &p->ch[i];
        PUT(c->pos); PUT(c->remaining); PUT(c->gate_rem); PUT(c->cur);
        PUT(c->vel); PUT(c->volume); PUT(c->program); PUT(c->pan);
        PUT(c->notetab); PUT(c->durtab);
        for (int k = 0; k < 4; k++) PUT(c->counter[k]);
        PUT(c->ended); PUT(c->ns);
        for (int k = 0; k < 8; k++) PUT(k < c->ns ? c->sound[k] : -1);
    }
#undef PUT
    return n;
}

/* ------------------------------------------------------------ MIDI file */
typedef struct {
    uint8_t *d;
    size_t n, cap;
} Buf;

static int bgrow(Buf *b, size_t k)
{
    if (b->n + k <= b->cap) return 0;
    size_t c = b->cap ? b->cap : 256;
    while (c < b->n + k) c *= 2;
    uint8_t *p = realloc(b->d, c);
    if (!p) return -1;
    b->d = p; b->cap = c;
    return 0;
}
static int braw(Buf *b, const void *p, size_t n)
{
    if (bgrow(b, n)) return -1;
    memcpy(b->d + b->n, p, n);
    b->n += n;
    return 0;
}
static void bu32be(Buf *b, uint32_t v)
{
    uint8_t x[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    braw(b, x, 4);
}
static int vlq(Buf *b, unsigned n)
{
    uint8_t tmp[5];
    int i = 0;
    tmp[i++] = (uint8_t)(n & 0x7F);
    n >>= 7;
    while (n && i < 5) { tmp[i++] = (uint8_t)(0x80 | (n & 0x7F)); n >>= 7; }
    for (int k = i - 1; k >= 0; k--) if (braw(b, &tmp[k], 1)) return -1;
    return 0;
}

typedef struct {
    int tick, seq, order;
    uint8_t data[16];
    int len;
} MEv;

typedef struct {
    MEv *e;
    int n, cap, seq;
} MLog;

static int mlog_add(MLog *g, int tick, int order, const uint8_t *data, int len)
{
    if (len < 0 || len > 16) return -1;
    if (g->n == g->cap) {
        int c = g->cap ? g->cap * 2 : 64;
        MEv *p = realloc(g->e, (size_t)c * sizeof *p);
        if (!p) return -1;
        g->e = p; g->cap = c;
    }
    MEv *e = &g->e[g->n++];
    e->tick = tick; e->order = order; e->seq = g->seq++; e->len = len;
    memcpy(e->data, data, (size_t)len);
    return 0;
}

static int mev_cmp(const void *a, const void *b)
{
    const MEv *x = a, *y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    if (x->order != y->order) return x->order - y->order;
    return x->seq - y->seq;
}

static int track_render(const MEv *ev, int n, int end_tick, Buf *out)
{
    Buf body = {0};
    int last = 0;
    qsort((void *)ev, (size_t)n, sizeof *ev, mev_cmp);
    for (int i = 0; i < n; i++) {
        if (vlq(&body, (unsigned)(ev[i].tick - last))) { free(body.d); return -1; }
        if (braw(&body, ev[i].data, (size_t)ev[i].len)) { free(body.d); return -1; }
        last = ev[i].tick;
    }
    if (vlq(&body, (unsigned)(end_tick > last ? end_tick - last : 0))) { free(body.d); return -1; }
    uint8_t end[3] = { 0xFF, 0x2F, 0x00 };
    braw(&body, end, 3);
    braw(out, "MTrk", 4);
    bu32be(out, (uint32_t)body.n);
    braw(out, body.d, body.n);
    free(body.d);
    return 0;
}

typedef struct {
    MLog ch[MUS_CHANS];
    MLog ctrl;
    int tempo_tick[64], tempo_val[64], ntempo;
    MtPlayer *player;
} Rec;

static void rec_midi(void *u, uint8_t st, uint8_t d1, uint8_t d2)
{
    Rec *r = u;
    int ch = st & 0x0F;
    int len = ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 2 : 3;
    uint8_t d[3] = { st, d1, d2 };
    int which = -1;
    for (int i = 0; i < MUS_CHANS; i++) if ((r->player->ch[i].midi_ch & 0x0F) == ch) { which = i; break; }
    if (which < 0) which = ch < MUS_CHANS ? ch : 0;
    int order = (st & 0xF0) == 0x90 ? 2 : (st & 0xF0) == 0x80 ? 1 : 0;
    mlog_add(&r->ch[which], r->player->tick, order, d, len);
}

static void rec_tempo(Rec *r, int tick, int T)
{
    if (r->ntempo < 64) { r->tempo_tick[r->ntempo] = tick; r->tempo_val[r->ntempo] = T; r->ntempo++; }
    uint8_t d[6] = { 0xFF, 0x51, 0x03, 0, 0, 0 };
    int us = (int)(msd_us_per_quarter(T) + 0.5);
    d[3] = (uint8_t)(us >> 16); d[4] = (uint8_t)(us >> 8); d[5] = (uint8_t)us;
    mlog_add(&r->ctrl, tick, 0, d, 6);
}

static uint64_t fnv_key(const int32_t *k, int w)
{
    uint64_t h = 14695981039346656037ull;
    for (int i = 0; i < w; i++) {
        uint32_t u = (uint32_t)k[i];
        h ^= u;
        h *= 1099511628211ull;
    }
    return h ? h : 1;
}

int mt_export(const uint8_t *blob, size_t len, const GmMap *gm, const char *song, const char *path)
{
    enum { MAXK = 240, MAXN = 200000 };
    MtPlayer p;
    Rec rec;
    memset(&rec, 0, sizeof rec);
    mt_init(&p);
    p.midi = rec_midi;
    p.midi_u = &rec;
    rec.player = &p;
    if (mt_start(&p, blob, len, gm, song)) return -1;
    rec_tempo(&rec, 0, p.tempo);
    int cap = 4096, nseen = 0, loop = -1, end = 0, nb = 8192;
    int32_t *keys = malloc((size_t)cap * MAXK * sizeof(int32_t));
    int *ticks = malloc((size_t)cap * sizeof(int));
    int *bucket = malloc((size_t)nb * sizeof(int));
    if (!keys || !ticks || !bucket) { free(keys); free(ticks); free(bucket); return -1; }
    for (int i = 0; i < nb; i++) bucket[i] = -1;
    for (int t = 0; t < MAXN; t++) {
        int32_t key[MAXK];
        int w = mt_state(&p, key, MAXK);
        uint64_t h = fnv_key(key, w);
        int found = -1;
        for (int slot = (int)(h & (unsigned)(nb - 1)); bucket[slot] >= 0; slot = (slot + 1) & (nb - 1)) {
            int i = bucket[slot];
            if (!memcmp(keys + (size_t)i * MAXK, key, (size_t)w * sizeof(int32_t))) { found = ticks[i]; break; }
        }
        if (found >= 0) { loop = found; end = t; break; }
        if (nseen == cap) {
            int nc = cap * 2;
            int32_t *nk = realloc(keys, (size_t)nc * MAXK * sizeof(int32_t));
            int *nt = realloc(ticks, (size_t)nc * sizeof(int));
            if (!nk || !nt) { free(nk ? nk : keys); free(nt ? nt : ticks); free(bucket); return -1; }
            keys = nk; ticks = nt; cap = nc;
        }
        if (nseen * 2 > nb) {
            int nnb = nb * 2;
            int *nbuck = malloc((size_t)nnb * sizeof(int));
            if (!nbuck) { free(keys); free(ticks); free(bucket); return -1; }
            for (int i = 0; i < nnb; i++) nbuck[i] = -1;
            for (int i = 0; i < nseen; i++) {
                uint64_t hh = fnv_key(keys + (size_t)i * MAXK, w);
                int slot = (int)(hh & (unsigned)(nnb - 1));
                while (nbuck[slot] >= 0) slot = (slot + 1) & (nnb - 1);
                nbuck[slot] = i;
            }
            free(bucket); bucket = nbuck; nb = nnb;
        }
        memcpy(keys + (size_t)nseen * MAXK, key, (size_t)w * sizeof(int32_t));
        ticks[nseen] = t;
        {
            int slot = (int)(h & (unsigned)(nb - 1));
            while (bucket[slot] >= 0) slot = (slot + 1) & (nb - 1);
            bucket[slot] = nseen;
        }
        nseen++;
        p.tick = t;
        int before = p.tempo;
        mt_score_tick(&p);
        if (p.tempo != before) rec_tempo(&rec, t, p.tempo);
        if (p.stopped) { end = t + 1; break; }
    }
    free(keys); free(ticks); free(bucket);
    if (!end) end = 1;
    if (loop >= 0) {
        uint8_t a[] = { 0xFF, 0x06, 10, 'l','o','o','p',' ','s','t','a','r','t' };
        uint8_t b[] = { 0xFF, 0x06, 8, 'l','o','o','p',' ','e','n','d' };
        /* vlq length is inside the meta already as a raw byte, not a vlq helper.
         * "loop start" is 10 bytes, "loop end" is 8. The byte after 0x06 is the
         * length, which for these short strings is a single-byte VLQ. */
        mlog_add(&rec.ctrl, loop, 0, a, (int)sizeof a);
        mlog_add(&rec.ctrl, end, 0, b, (int)sizeof b);
    }
    Buf file = {0};
    braw(&file, "MThd", 4);
    bu32be(&file, 6);
    uint8_t hdr[6] = { 0, 1, 0, (uint8_t)(1 + MUS_CHANS), 0, 24 };
    braw(&file, hdr, 6);
    if (track_render(rec.ctrl.e, rec.ctrl.n, end, &file)) { free(file.d); return -1; }
    for (int i = 0; i < MUS_CHANS; i++) {
        if (track_render(rec.ch[i].e, rec.ch[i].n, end, &file)) { free(file.d); return -1; }
        free(rec.ch[i].e);
    }
    free(rec.ctrl.e);
    FILE *f = fopen(path, "wb");
    if (!f) { free(file.d); return -1; }
    fwrite(file.d, 1, file.n, f);
    fclose(f);
    free(file.d);
    return 0;
}

int mus_export_dir(const char *gdir, const char *outdir, const char *mapfile)
{
    GmMap map;
    int wrote = 0;
    gm_map_init(&map);
    if (mapfile && mapfile[0]) gm_map_load(&map, mapfile);
    if (MUS_MKDIR(outdir) && errno != EEXIST) return -1;
    for (int i = 0; i < MUS_SONGS; i++) {
        size_t len = 0;
        uint8_t *res = sar_load(gdir, SONG_ARC[i], SONG_IDX[i], 1, &len);
        char path[1024];
        const uint8_t *blobB;
        size_t bl;
        if (!res) { fprintf(stderr, "[midi] %s: not in the game data\n", SONGS[i]); continue; }
        if (msd_split(res, len, &blobB, &bl)) { free(res); continue; }
        const uint8_t *A = res + 4;
        size_t al = (size_t)(blobB - A);
        snprintf(path, sizeof path, "%s/%s.mid", outdir, SONGS[i]);
        if (!mt_valid(A, al)) {
            fprintf(stderr, "[midi] %s: no Roland arrangement\n", SONGS[i]);
            free(res);
            continue;
        }
        if (mt_export(A, al, &map, SONGS[i], path))
            fprintf(stderr, "[midi] %s: export failed\n", SONGS[i]);
        else { fprintf(stderr, "[midi] %s\n", path); wrote++; }
        free(res);
    }
    return wrote ? wrote : -1;
}

/* --------------------------------------------------------------- files */
static int exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

int mus_find_override(const char *name, const char *const *dirs, int ndirs, char *out, size_t n)
{
    if (!name || !name[0]) return 0;
    for (int i = 0; i < ndirs; i++) {
        if (!dirs[i] || !dirs[i][0]) continue;
        snprintf(out, n, "%s/music/%s.ogg", dirs[i], name);
        if (exists(out)) return 1;
        snprintf(out, n, "%s/music/%s.mid", dirs[i], name);
        if (exists(out)) return 1;
    }
    return 0;
}

int mus_find_soundfont(const char *explicit_path, const char *const *dirs, int ndirs, char *out, size_t n)
{
    static const char *names[] = {
        "music.sf2", "GeneralUser-GS.sf2", "GeneralUser GS v1.471.sf2",
        "FluidR3_GM.sf2", "TimGM6mb.sf2", NULL
    };
    if (explicit_path && explicit_path[0] && exists(explicit_path)) {
        snprintf(out, n, "%s", explicit_path);
        return 1;
    }
    for (int i = 0; i < ndirs; i++) {
        if (!dirs[i] || !dirs[i][0]) continue;
        for (int k = 0; names[k]; k++) {
            snprintf(out, n, "%s/%s", dirs[i], names[k]);
            if (exists(out)) return 1;
            snprintf(out, n, "%s/music/%s", dirs[i], names[k]);
            if (exists(out)) return 1;
        }
        if (explicit_path && explicit_path[0]) {
            const char *base = explicit_path;
            for (const char *p = explicit_path; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
            snprintf(out, n, "%s/%s", dirs[i], base);
            if (exists(out)) return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------- .mid playback */
typedef struct Mev {
    int tick;
    int kind;               /* 0 channel, 1 tempo (us per quarter), 2 loop start, 3 loop end */
    uint8_t st, d1, d2;
    int uspq;
} Mev;

struct MidiSong {
    Mev *ev;
    int n, idx, ppq, uspq;
    int loop_a, loop_b;
    double pos;
};

static int rd_vlq(const uint8_t *p, size_t n, size_t *i, unsigned *o)
{
    unsigned v = 0;
    for (int k = 0; k < 4; k++) {
        if (*i >= n) return -1;
        uint8_t b = p[(*i)++];
        v = (v << 7) | (b & 0x7F);
        if (!(b & 0x80)) { *o = v; return 0; }
    }
    return -1;
}

static int mev_push(MidiSong *s, Mev e)
{
    Mev *p = realloc(s->ev, (size_t)(s->n + 1) * sizeof *p);
    if (!p) return -1;
    s->ev = p;
    s->ev[s->n++] = e;
    return 0;
}

static int mev_tick_cmp(const void *a, const void *b)
{
    const Mev *x = a, *y = b;
    return x->tick < y->tick ? -1 : x->tick > y->tick ? 1 : 0;
}

static int parse_track(MidiSong *s, const uint8_t *p, size_t n)
{
    size_t i = 0;
    unsigned tick = 0;
    uint8_t run = 0;
    while (i < n) {
        unsigned d;
        if (rd_vlq(p, n, &i, &d)) return -1;
        tick += d;
        if (i >= n) return -1;
        uint8_t st = p[i];
        if (st & 0x80) { i++; run = st; }
        else st = run;
        if (!st) return -1;
        if (st == 0xFF) {
            if (i >= n) return -1;
            uint8_t kind = p[i++];
            unsigned len;
            if (rd_vlq(p, n, &i, &len) || i + len > n) return -1;
            if (kind == 0x2F) return 0;
            if (kind == 0x51 && len >= 3) {
                Mev e; memset(&e, 0, sizeof e);
                e.tick = (int)tick; e.kind = 1;
                e.uspq = (p[i] << 16) | (p[i + 1] << 8) | p[i + 2];
                if (e.uspq < 1) e.uspq = 500000;
                if (mev_push(s, e)) return -1;
            } else if (kind == 0x06 && len > 0 && len < 64) {
                char text[64];
                memcpy(text, p + i, len); text[len] = 0;
                for (unsigned k = 0; k < len; k++) text[k] = (char)tolower((unsigned char)text[k]);
                Mev e; memset(&e, 0, sizeof e);
                e.tick = (int)tick;
                if (strstr(text, "loop start")) e.kind = 2;
                else if (strstr(text, "loop end")) e.kind = 3;
                if (e.kind && mev_push(s, e)) return -1;
            }
            i += len;
        } else if (st == 0xF0 || st == 0xF7) {
            unsigned len;
            if (rd_vlq(p, n, &i, &len) || i + len > n) return -1;
            i += len;
        } else {
            int need = ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
            if (i + (size_t)need > n) return -1;
            Mev e; memset(&e, 0, sizeof e);
            e.tick = (int)tick; e.st = st; e.d1 = p[i++];
            if (need == 2) e.d2 = p[i++];
            if (mev_push(s, e)) return -1;
        }
    }
    return 0;
}

MidiSong *midi_song_open(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 14 || sz > 32 * 1024 * 1024) { fclose(f); return NULL; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
    fclose(f);
    if (memcmp(buf, "MThd", 4)) { free(buf); return NULL; }
    unsigned hlen = (buf[4] << 24) | (buf[5] << 16) | (buf[6] << 8) | buf[7];
    if (hlen < 6 || 8 + hlen > (size_t)sz) { free(buf); return NULL; }
    int format = (buf[8] << 8) | buf[9];
    int ntr = (buf[10] << 8) | buf[11];
    int div = (buf[12] << 8) | buf[13];
    if (format > 1 || div <= 0 || (div & 0x8000)) { free(buf); return NULL; }
    MidiSong *s = calloc(1, sizeof *s);
    if (!s) { free(buf); return NULL; }
    s->ppq = div; s->uspq = 500000; s->loop_a = s->loop_b = -1;
    size_t i = 8 + hlen;
    for (int t = 0; t < ntr && i + 8 <= (size_t)sz; t++) {
        if (memcmp(buf + i, "MTrk", 4)) break;
        unsigned len = (buf[i + 4] << 24) | (buf[i + 5] << 16) | (buf[i + 6] << 8) | buf[i + 7];
        i += 8;
        if (i + len > (size_t)sz) break;
        if (parse_track(s, buf + i, len)) { midi_song_close(s); free(buf); return NULL; }
        i += len;
    }
    free(buf);
    qsort(s->ev, (size_t)s->n, sizeof(Mev), mev_tick_cmp);
    for (int k = 0; k < s->n; k++) {
        if (s->ev[k].kind == 2) s->loop_a = s->ev[k].tick;
        if (s->ev[k].kind == 3) s->loop_b = s->ev[k].tick;
        if (s->ev[k].kind == 1 && s->ev[k].tick == 0) s->uspq = s->ev[k].uspq;
    }
    if (s->loop_a < 0 || s->loop_b <= s->loop_a) { s->loop_a = 0; s->loop_b = -1; }
    return s;
}

void midi_song_close(MidiSong *s)
{
    if (!s) return;
    free(s->ev);
    free(s);
}

int midi_song_ppq(const MidiSong *s) { return s ? s->ppq : 0; }

static void song_rewind(MidiSong *s, int tick)
{
    s->pos = tick;
    s->idx = 0;
    s->uspq = 500000;
    while (s->idx < s->n && s->ev[s->idx].tick < tick) {
        if (s->ev[s->idx].kind == 1) s->uspq = s->ev[s->idx].uspq;
        s->idx++;
    }
}

void midi_song_sample(MidiSong *s, int rate, MusMidiFn sink, void *sink_u,
                      void (*alloff)(void *), void *all_u)
{
    int spun = 0;
    if (!s || rate < 1 || !s->n) return;
    double step = (double)s->ppq * 1e6 / ((double)rate * (double)(s->uspq > 0 ? s->uspq : 500000));
    s->pos += step;
    for (;;) {
        int hit_end = s->idx >= s->n;
        int hit_loop = s->loop_b >= 0 && s->pos >= s->loop_b;
        if (hit_loop || hit_end) {
            if (spun) break;
            spun = 1;
            if (alloff) alloff(all_u);
            song_rewind(s, s->loop_b >= 0 ? s->loop_a : 0);
            continue;
        }
        if (s->ev[s->idx].tick > s->pos) break;
        Mev *e = &s->ev[s->idx++];
        if (e->kind == 1) s->uspq = e->uspq > 0 ? e->uspq : 500000;
        else if (e->kind == 0 && sink) sink(sink_u, e->st, e->d1, e->d2);
    }
}

int midi_file_first_note(const char *path, int *ppq, int *loop)
{
    MidiSong *s = midi_song_open(path);
    int note = -1;
    if (!s) return -1;
    if (ppq) *ppq = s->ppq;
    if (loop) *loop = s->loop_b >= 0;
    for (int i = 0; i < s->n; i++)
        if (s->ev[i].kind == 0 && (s->ev[i].st & 0xF0) == 0x90 && s->ev[i].d2) { note = s->ev[i].d1; break; }
    midi_song_close(s);
    return note;
}
