#pragma once

#include "pc98/mdrv/data.h"

// Runs the MDRV98 sound driver on an emulated YM2608, as pc98/pmd/driver.h
// runs PMD. pc98/mdrv/state.h holds its state for the parts.

typedef struct MDRV MDRV;

typedef struct {
    // The stereo sum of the music.
    int32_t music[2];

    // The stereo sum of the effects, with the SSG channels they hold.
    int32_t effects[2];
} MDRV_FRAME;

// Plays MDRV98 3.4f music and effects on one YM2608 at 48000 Hz. The FM
// balance (0 to 127) and the rhythm balance (0 to 63) subtract from the
// volume.
RESULT Mdrv_Create(
    const MDRV_SONG *songs, size_t song_count, const MDRV_EFFECTS *effects,
    uint8_t fm_balance, uint8_t rhythm_balance, const ALLOCATOR *allocator,
    MDRV **out);

// Plays a zero-based song from its start and cancels the effects.
void Mdrv_Play(MDRV *mdrv, size_t song);

// Plays a one-based effect; zero does nothing.
void Mdrv_PlayEffect(MDRV *mdrv, uint16_t effect);

// Silences the music and the effects.
void Mdrv_Stop(MDRV *mdrv);

// Fades as command F0 does. Values 0 to 127 fade out and 128 to 255 fade
// in. The low seven bits give the interval in timer B IRQs, where 0 means
// 256. A fade-out stops playback once it reaches silence.
void Mdrv_Fade(MDRV *mdrv, uint8_t interval);

// Renders the sums of the music and the effects, without clipping or DC
// removal. An SSG channel that an effect holds at the end of a frame counts
// as effects. A nullptr output discards the frames. Malformed data is
// fatal.
void Mdrv_Render(MDRV *mdrv, MDRV_FRAME *output, size_t frames);
