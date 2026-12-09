/* musout.h — where MIDI music becomes sound.
 *
 * TinySoundFont renders a user-supplied .sf2 into the SDL stream. On Windows,
 * music=midi-native instead hands the same short messages to midiOutShortMsg
 * (the Microsoft GS wavetable, when that is the MIDI mapper). Ogg Vorbis
 * overrides are decoded with stb_vorbis and mixed as a loop. */
#ifndef ZEL_MUSOUT_H
#define ZEL_MUSOUT_H
#include <stddef.h>
#include <stdint.h>

typedef struct MusOut MusOut;

/* native_only: Windows MIDI mapper, no soundfont. Otherwise load sf2_path.
 * NULL when the device cannot be opened. */
MusOut *musout_open(int native_only, const char *sf2_path, int rate);
void    musout_close(MusOut *o);
void    musout_midi(void *o, uint8_t status, uint8_t d1, uint8_t d2);
void    musout_all_off(void *o);
/* One mono sample in about -1..1. Native output returns 0 (the OS synth
 * plays on its own device). */
float   musout_sample(MusOut *o);
/* Fill `n` mono samples in one synth call. A native MIDI port writes silence
 * (the OS synth plays elsewhere). */
void    musout_render(MusOut *o, float *dst, int n);
/* How many times the software synth has rendered a block since it was opened. */
int     musout_render_calls(const MusOut *o);
/* Write the one-preset square-wave SoundFont used by the tests. 0 on success. */
int     mus_write_test_sf2(const char *path);
/* Windows MIDI mapper master volume.  Software output ignores this and uses
 * the sample the mixer scales itself. */
void    musout_set_gain(MusOut *o, float gain);
void    musout_set_rate(MusOut *o, int rate);
int     musout_is_native(const MusOut *o);
int     musout_native_possible(void);

typedef struct OggLoop OggLoop;
OggLoop *ogg_open(const char *path);
void     ogg_close(OggLoop *o);
float    ogg_sample(OggLoop *o, int device_rate);

/* Build a one-preset square-wave SoundFont and render a note. *rms is the
 * level of that note. 0 on success. Used by test_audio.c; no file is kept. */
int mus_selftest(float *rms);

#endif
