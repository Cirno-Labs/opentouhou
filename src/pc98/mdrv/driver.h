#pragma once

#include "pc98/mdrv/data.h"
#include "pc98/mdrv/sequence.h"
#include "pc98/mdrv/types.h"
#include "pc98/mdrv/voice.h"
#include "pc98/opna.h"

// Ports the MDRV98 sound driver, playing its song and effect data on an
// emulated YM2608, as pc98/pmd/driver.h does for PMD.

// Holds a song with its FM and SSG programs decoded.
typedef struct {
    const MDRV_SONG *asset;
    MDRV_FM_PROGRAM *fm;
    MDRV_SSG_PROGRAM *ssg;
} MDRV_DECODED_SONG;

// Combines the chip, the voices and the music and effect sequences into
// the driver pc98/mdrv.h exposes.
struct MDRV {
    OPNA *chip;
    MDRV_DECODED_SONG *songs;
    size_t song_count;
    size_t song;
    const MDRV_EFFECTS *effects;
    MDRV_SSG_PROGRAM *effect_programs;
    MDRV_SEQUENCE music_sequence;
    MDRV_SEQUENCE effect_sequence;
    MDRV_VOICE music[10];
    MDRV_VOICE effect[3];
    MDRV_SSG_PROGRAM patterns[6];
    uint8_t registers[512];
    uint8_t rhythm[6];
    uint8_t music_mixer;
    uint8_t music_noise;
    uint8_t fm_balance;
    uint8_t rhythm_balance;
    uint8_t timer_b;
    uint8_t fade_interval;
    uint8_t fade_counter;
    uint8_t fade_direction;
    uint8_t fade_amount;
    bool fading;
};

typedef struct {
    int32_t music[2];
    int32_t effects[2];
} MDRV_FRAME;

// Plays MDRV98 3.4f music and effects on one YM2608 at 48000 Hz. The FM
// balance (0..127) and rhythm balance (0..63) subtract from the driver
// volume.
RESULT Mdrv_Create(
    const MDRV_SONG *songs, size_t song_count, const MDRV_EFFECTS *effects,
    uint8_t fm_balance, uint8_t rhythm_balance, const ALLOCATOR *allocator,
    MDRV **out);

// Plays a zero-based song from its start and cancels the effects. Unlike
// Pmd_, MDRV98 holds its whole song table: Mdrv_Create decodes the FM and
// SSG programs of every song once, so a song is picked by its index.
void Mdrv_Play(MDRV *mdrv, size_t song);

// Plays a one-based effect; zero does nothing.
void Mdrv_PlayEffect(MDRV *mdrv, uint16_t effect);

// Silences the music and the effects.
void Mdrv_Stop(MDRV *mdrv);

// Fades as command F0 does: 0..127 fade out and 128..255 fade in, with the
// low seven bits as the interval in timer B IRQs, where zero means 256. A
// fade-out stops playback at full attenuation. Unlike Pmd_Fade, the
// argument is an interval, because MDRV98 fades by one step per interval.
void Mdrv_Fade(MDRV *mdrv, uint8_t interval);

// Renders frames on the chip's own clock as music and effect sums, without
// clipping or DC removal. An SSG channel counts as effects while an effect
// holds it at the end of the frame. A null output discards the frames.
// Malformed song data is fatal.
void Mdrv_Render(MDRV *mdrv, MDRV_FRAME *output, size_t frames);
