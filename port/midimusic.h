/* midimusic.h — MIDI music for the port.
 *
 * Zeliard stores every score twice (docs/MUSIC.md). Blob A is the Roland
 * MT-32 arrangement: MIDI note numbers, program changes, volume, pan and the
 * same 118.35 Hz tempo clock as the AdLib side. Blob B is the OPL2 / Tandy /
 * PC-speaker arrangement msd.c already plays. This player follows blob A in
 * real time and, when a score has no usable blob A, translates blob B's event
 * log through an editable General MIDI map.
 *
 * Sound effects are not touched. A .mid or .ogg file in hd/music or mods/music
 * replaces what you hear; the original score still runs so the game's sync
 * bytes and fade keep their timing. */
#ifndef ZEL_MIDIMUSIC_H
#define ZEL_MIDIMUSIC_H
#include <stddef.h>
#include <stdint.h>

enum { MUS_OPL = 0, MUS_MIDI = 1, MUS_NATIVE = 2, MUS_AUTO = -1 };

int         mus_engine_by_name(const char *s);          /* opl, midi, midi-native; else -1 */
const char *mus_engine_name(int engine);

#define MUS_SONGS 17
#define MUS_CHANS 9

/* Built-in MT-32 preset -> GM program, plus optional file overrides.
 * song[s][ch] and opl[patch] are -1 until a map file sets them. */
typedef struct GmMap {
    uint8_t mt32[128];
    int16_t song[MUS_SONGS][10];
    int16_t opl[128];
} GmMap;

void gm_map_init(GmMap *m);
/* 0 when the file was read (unknown lines are skipped). -1 when it is missing. */
int  gm_map_load(GmMap *m, const char *path);
int  gm_song_index(const char *name);
/* GM program for an MT-32 preset on this song/channel. Drums (ch 9) stay 0. */
int  gm_mt32_program(const GmMap *m, const char *song, int ch, int mt32);
/* GM program for an OPL patch. patch15 is the 15-byte record; mean_pitch is
 * the heuristic's register hint (middle C is 60). */
int  gm_opl_program(const GmMap *m, const char *song, int ch, int patch,
                    const uint8_t *patch15, int mean_pitch);
int  gm_program_for_opl(const uint8_t *patch15, int mean_pitch);

/* ---- blob A player (MSCMT.DRV, docs/MUSIC.md §5) ---- */

typedef void (*MusMidiFn)(void *u, uint8_t status, uint8_t d1, uint8_t d2);

typedef struct MtChan {
    uint16_t pos;
    uint8_t  midi_ch;
    int      remaining, gate_rem;
    int      cur;                    /* last note, -1 = none */
    uint8_t  vel, volume, pan;
    int      program;                /* MT-32 preset, -1 = none */
    int      notetab, durtab;        /* -1 = not selected */
    uint8_t  counter[4];
    uint8_t  ended;
    uint8_t  sound[8];
    int      ns;
    int      idx;
} MtChan;

typedef struct MtPlayer {
    const uint8_t *b;
    size_t   len;
    uint16_t note_tables, dur_tables;
    MtChan   ch[MUS_CHANS];
    uint8_t  sync[5];                /* FF21..FF25 */
    uint8_t  tempo, tempo_acc;
    uint8_t  stopped, paused, music_off;
    uint8_t  fade_wait;
    uint8_t  silent;                 /* advance the score, emit nothing */
    int      tick;                   /* score ticks since start */
    int      score_ticks;
    char     song[16];
    const GmMap *gm;
    MusMidiFn midi;
    void     *midi_u;
} MtPlayer;

int  mt_valid(const uint8_t *blobA, size_t len);
void mt_init(MtPlayer *p);
int  mt_start(MtPlayer *p, const uint8_t *blobA, size_t len, const GmMap *gm, const char *song);
void mt_score_tick(MtPlayer *p);
void mt_driver_tick(MtPlayer *p);    /* one 118.35 Hz tick, same accumulator as msd.c */
void mt_stop(MtPlayer *p);
void mt_pause(MtPlayer *p, int on);
void mt_enable(MtPlayer *p, int on);
int  mt_state(const MtPlayer *p, int32_t *out, int max);

/* Write one Standard MIDI file (type 1, 24 ticks/quarter, one loop body and
 * "loop start" / "loop end" markers). 0 on success. */
int  mt_export(const uint8_t *blobA, size_t len, const GmMap *gm, const char *song, const char *path);

/* Every score the game names, into dir/<name>.mid. Returns how many files
 * were written, or -1 when the game data has none. */
int  mus_export_dir(const char *gdir, const char *outdir, const char *mapfile);

/* hd/music/<name>.ogg then .mid, in each root. 1 and a path when found. */
int  mus_find_override(const char *name, const char *const *dirs, int ndirs, char *out, size_t n);
/* A .sf2 next to those roots, or `explicit` when that path exists. */
int  mus_find_soundfont(const char *explicit_path, const char *const *dirs, int ndirs, char *out, size_t n);

/* A replacement .mid, played on the audio clock and looped (loop markers, or
 * the whole file). */
typedef struct MidiSong MidiSong;
MidiSong *midi_song_open(const char *path);
void      midi_song_close(MidiSong *s);
/* Advance one sample at `rate`. Calls sink for each due event. Calls alloff
 * when the playhead jumps back to the loop point. */
void      midi_song_sample(MidiSong *s, int rate, MusMidiFn sink, void *sink_u,
                           void (*alloff)(void *), void *all_u);
int       midi_song_ppq(const MidiSong *s);
/* First note-on in the file, or -1. *loop is 1 when a loop marker is present. */
int       midi_file_first_note(const char *path, int *ppq, int *loop);

#endif
