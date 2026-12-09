/* musout.c — TinySoundFont, optional Windows midiOut, Ogg loops. */
#include "musout.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#endif

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnull-pointer-subtraction"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-pointer-subtraction"
#endif
#define TSF_IMPLEMENTATION
#include "third_party/tinysoundfont/tsf.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define STB_VORBIS_HEADER_ONLY
#include "third_party/stb/stb_vorbis.c"

struct MusOut {
    tsf *font;
    int rate;
    int native;
    int renders;
#ifdef _WIN32
    HMIDIOUT hout;
    int hout_open;
#endif
};

int musout_native_possible(void)
{
#ifdef _WIN32
    return 1;
#else
    return 0;
#endif
}

static void prime(MusOut *o)
{
    if (!o->font) return;
    for (int c = 0; c < 16; c++)
        tsf_channel_set_presetnumber(o->font, c, 0, c == 9);
}

MusOut *musout_open(int native_only, const char *sf2_path, int rate)
{
    MusOut *o = calloc(1, sizeof *o);
    if (!o) return NULL;
    o->rate = rate > 0 ? rate : 44100;
#ifdef _WIN32
    if (native_only) {
        if (midiOutOpen(&o->hout, MIDI_MAPPER, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            free(o);
            return NULL;
        }
        o->hout_open = 1;
        o->native = 1;
        return o;
    }
#else
    (void)native_only;
#endif
    if (!sf2_path) { free(o); return NULL; }
    o->font = tsf_load_filename(sf2_path);
    if (!o->font) { free(o); return NULL; }
    tsf_set_output(o->font, TSF_MONO, o->rate, 0);
    /* GeneralUser-style banks spawn several layers per note and leave them
     * releasing. Without a ceiling the voice list grows until the callback
     * cannot finish a buffer. 64 is enough for the nine-part scores; the
     * quietest releasing voice is stolen past that. */
    tsf_set_max_voices(o->font, 64);
    prime(o);
    return o;
}

void musout_close(MusOut *o)
{
    if (!o) return;
    if (o->font) tsf_close(o->font);
#ifdef _WIN32
    if (o->hout_open) midiOutClose(o->hout);
#endif
    free(o);
}

void musout_set_rate(MusOut *o, int rate)
{
    if (!o || rate < 1 || rate == o->rate) return;
    o->rate = rate;
    if (o->font) tsf_set_output(o->font, TSF_MONO, rate, 0);
}

int musout_is_native(const MusOut *o) { return o && o->native; }

void musout_midi(void *p, uint8_t status, uint8_t d1, uint8_t d2)
{
    MusOut *o = p;
    int cmd, ch;
    if (!o) return;
#ifdef _WIN32
    if (o->native) {
        DWORD msg = (DWORD)status | ((DWORD)d1 << 8) | ((DWORD)d2 << 16);
        midiOutShortMsg(o->hout, msg);
        return;
    }
#endif
    if (!o->font) return;
    cmd = status & 0xF0;
    ch = status & 0x0F;
    if (cmd == 0x90 && d2 == 0) cmd = 0x80;
    if (cmd == 0x90) tsf_channel_note_on(o->font, ch, d1, d2 / 127.0f);
    else if (cmd == 0x80) tsf_channel_note_off(o->font, ch, d1);
    else if (cmd == 0xB0) tsf_channel_midi_control(o->font, ch, d1, d2);
    else if (cmd == 0xC0) tsf_channel_set_presetnumber(o->font, ch, d1, ch == 9);
    else if (cmd == 0xE0) tsf_channel_set_pitchwheel(o->font, ch, (int)d1 | ((int)d2 << 7));
}

void musout_all_off(void *p)
{
    MusOut *o = p;
    if (!o) return;
    for (int c = 0; c < 16; c++) musout_midi(o, (uint8_t)(0xB0 | c), 123, 0);
}

void musout_set_gain(MusOut *o, float gain)
{
#ifdef _WIN32
    unsigned v;
    if (!o || !o->native) return;
    if (gain < 0.f) gain = 0.f;
    if (gain > 1.f) gain = 1.f;
    v = (unsigned)(gain * 65535.f);
    midiOutSetVolume(o->hout, v | (v << 16));
#else
    (void)o; (void)gain;
#endif
}

float musout_sample(MusOut *o)
{
    float s = 0;
    musout_render(o, &s, 1);
    return s;
}

void musout_render(MusOut *o, float *dst, int n)
{
    int i;
    if (!dst || n <= 0) return;
    if (!o || !o->font) { memset(dst, 0, (size_t)n * sizeof(float)); return; }
    o->renders++;
    tsf_render_float(o->font, dst, n, 0);
    for (i = 0; i < n; i++) {
        if (dst[i] > 1.f) dst[i] = 1.f;
        else if (dst[i] < -1.f) dst[i] = -1.f;
    }
}

int musout_render_calls(const MusOut *o) { return o ? o->renders : 0; }

/* ---------------------------------------------------------------- ogg */
struct OggLoop {
    stb_vorbis *v;
    int rate;
    float buf[1024];
    int n, i;
    float held, frac;
};

OggLoop *ogg_open(const char *path)
{
    int err = 0;
    stb_vorbis *v = stb_vorbis_open_filename(path, &err, NULL);
    OggLoop *o;
    if (!v) return NULL;
    o = calloc(1, sizeof *o);
    if (!o) { stb_vorbis_close(v); return NULL; }
    o->v = v;
    o->rate = (int)stb_vorbis_get_info(v).sample_rate;
    if (o->rate < 1) o->rate = 44100;
    return o;
}

void ogg_close(OggLoop *o)
{
    if (!o) return;
    if (o->v) stb_vorbis_close(o->v);
    free(o);
}

static float ogg_pull(OggLoop *o)
{
    if (o->i >= o->n) {
        int got = stb_vorbis_get_samples_float_interleaved(o->v, 1, o->buf, 1024);
        if (got <= 0) {
            stb_vorbis_seek_start(o->v);
            got = stb_vorbis_get_samples_float_interleaved(o->v, 1, o->buf, 1024);
            if (got <= 0) return 0;
        }
        o->n = got;
        o->i = 0;
    }
    return o->buf[o->i++];
}

float ogg_sample(OggLoop *o, int device_rate)
{
    float step;
    if (!o || device_rate < 1) return 0;
    step = (float)o->rate / (float)device_rate;
    o->frac += step;
    while (o->frac >= 1.f) {
        o->frac -= 1.f;
        o->held = ogg_pull(o);
    }
    return o->held * 0.5f;
}

/* ------------------------------------------------- synthetic SoundFont */
typedef struct { uint8_t *d; size_t n, cap; } Bld;

static int braw(Bld *b, const void *p, size_t n)
{
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 256;
        while (c < b->n + n) c *= 2;
        uint8_t *q = realloc(b->d, c);
        if (!q) return -1;
        b->d = q; b->cap = c;
    }
    memcpy(b->d + b->n, p, n);
    b->n += n;
    return 0;
}
static void bu16(Bld *b, unsigned v) { uint8_t x[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; braw(b, x, 2); }
static void bu32(Bld *b, unsigned v)
{
    uint8_t x[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    braw(b, x, 4);
}
static size_t bchunk(Bld *b, const char *id)
{
    braw(b, id, 4);
    size_t at = b->n;
    bu32(b, 0);
    return at;
}
static void bclose(Bld *b, size_t at)
{
    unsigned n = (unsigned)(b->n - at - 4);
    b->d[at] = (uint8_t)n; b->d[at + 1] = (uint8_t)(n >> 8);
    b->d[at + 2] = (uint8_t)(n >> 16); b->d[at + 3] = (uint8_t)(n >> 24);
    if (n & 1) { uint8_t z = 0; braw(b, &z, 1); }
}
static void bname(Bld *b, const char *s)
{
    char n[20];
    memset(n, 0, 20);
    snprintf(n, 20, "%s", s);
    braw(b, n, 20);
}
static void bgen(Bld *b, unsigned oper, unsigned amt) { bu16(b, oper); bu16(b, amt); }

static uint8_t *build_sf2(size_t *out_n)
{
    enum { N = 128, PAD = 46 };
    int16_t pcm[N + PAD];
    Bld b = {0};
    size_t riff, info, sdta, smpl, pdta;
    for (int i = 0; i < N; i++) pcm[i] = (i < N / 2) ? 16000 : -16000;
    for (int i = 0; i < PAD; i++) pcm[N + i] = 0;
    riff = bchunk(&b, "RIFF");
    braw(&b, "sfbk", 4);
    info = bchunk(&b, "LIST");
    braw(&b, "INFO", 4);
    {
        size_t c = bchunk(&b, "ifil"); bu16(&b, 2); bu16(&b, 1); bclose(&b, c);
        c = bchunk(&b, "isng"); braw(&b, "EMU8000", 8); bclose(&b, c);
        c = bchunk(&b, "INAM"); braw(&b, "sine", 5); bclose(&b, c);
    }
    bclose(&b, info);
    sdta = bchunk(&b, "LIST");
    braw(&b, "sdta", 4);
    smpl = bchunk(&b, "smpl");
    braw(&b, pcm, sizeof pcm);
    bclose(&b, smpl);
    bclose(&b, sdta);
    pdta = bchunk(&b, "LIST");
    braw(&b, "pdta", 4);
    {
        size_t c = bchunk(&b, "phdr");
        bname(&b, "piano"); bu16(&b, 0); bu16(&b, 0); bu16(&b, 0); bu32(&b, 0); bu32(&b, 0); bu32(&b, 0);
        bname(&b, "EOP"); bu16(&b, 0); bu16(&b, 0); bu16(&b, 1); bu32(&b, 0); bu32(&b, 0); bu32(&b, 0);
        bclose(&b, c);
        c = bchunk(&b, "pbag"); bu16(&b, 0); bu16(&b, 0); bu16(&b, 1); bu16(&b, 0); bclose(&b, c);
        c = bchunk(&b, "pmod");
        for (int i = 0; i < 10; i++) { uint8_t z = 0; braw(&b, &z, 1); }
        bclose(&b, c);
        c = bchunk(&b, "pgen"); bgen(&b, 41, 0); bgen(&b, 0, 0); bclose(&b, c);
        c = bchunk(&b, "inst");
        bname(&b, "sine"); bu16(&b, 0);
        bname(&b, "EOI"); bu16(&b, 1);
        bclose(&b, c);
        c = bchunk(&b, "ibag"); bu16(&b, 0); bu16(&b, 0); bu16(&b, 5); bu16(&b, 0); bclose(&b, c);
        c = bchunk(&b, "imod");
        for (int i = 0; i < 10; i++) { uint8_t z = 0; braw(&b, &z, 1); }
        bclose(&b, c);
        c = bchunk(&b, "igen");
        bgen(&b, 43, 0x7F00);             /* key range 0..127 */
        bgen(&b, 44, 0x7F00);             /* velocity range */
        bgen(&b, 58, 60);                 /* root key */
        bgen(&b, 54, 1);                  /* loop */
        bgen(&b, 53, 0);                  /* sample id */
        bgen(&b, 0, 0);
        bclose(&b, c);
        c = bchunk(&b, "shdr");
        bname(&b, "sine");
        bu32(&b, 0); bu32(&b, N); bu32(&b, 0); bu32(&b, N); bu32(&b, 44100);
        { uint8_t p = 60, corr = 0; braw(&b, &p, 1); braw(&b, &corr, 1); }
        bu16(&b, 0); bu16(&b, 1);
        bname(&b, "EOS");
        bu32(&b, 0); bu32(&b, 0); bu32(&b, 0); bu32(&b, 0); bu32(&b, 0);
        { uint8_t z[2] = {0, 0}; braw(&b, z, 2); }
        bu16(&b, 0); bu16(&b, 0);
        bclose(&b, c);
    }
    bclose(&b, pdta);
    bclose(&b, riff);
    *out_n = b.n;
    return b.d;
}

int mus_write_test_sf2(const char *path)
{
    size_t n = 0;
    uint8_t *sf = build_sf2(&n);
    FILE *f;
    if (!sf || !path) { free(sf); return -1; }
    f = fopen(path, "wb");
    if (!f || fwrite(sf, 1, n, f) != n) { if (f) fclose(f); free(sf); return -1; }
    fclose(f);
    free(sf);
    return 0;
}

int mus_selftest(float *rms)
{
    size_t n = 0;
    uint8_t *sf = build_sf2(&n);
    tsf *f;
    float acc = 0;
    const int N = 2000;
    if (!sf) return -1;
    f = tsf_load_memory(sf, (int)n);
    free(sf);
    if (!f) return -1;
    tsf_set_output(f, TSF_MONO, 44100, 0);
    if (!tsf_channel_set_presetnumber(f, 0, 0, 0)) { tsf_close(f); return -1; }
    tsf_channel_note_on(f, 0, 60, 1.0f);
    for (int i = 0; i < N; i++) {
        float s = 0;
        tsf_render_float(f, &s, 1, 0);
        acc += s * s;
    }
    tsf_close(f);
    if (rms) *rms = sqrtf(acc / N);
    return (rms && *rms > 0.02f) ? 0 : -1;
}
