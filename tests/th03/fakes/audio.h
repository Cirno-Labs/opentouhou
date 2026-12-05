#pragma once

// A fake th03/audio.c. Each call logs its name with Fake_Called. The
// queries return what fake_Audio holds, and every command, with each
// audible effect (not a negative id), appends to fake_Audio.calls in call
// order. fake_Audio outlives Fake_Reset: a test clears it with
// FakeAudio_Reset.

#include "th03/audio.h"

#include <stddef.h>
#include <stdint.h>

#define FAKE_AUDIO_MAX_CALLS 8192

// Matches any value in FakeAudio_Count.
#define FAKE_AUDIO_ANY INT16_MIN

typedef enum {
    FAKE_AUDIO_LOAD_SONG,
    FAKE_AUDIO_START_SONG,
    FAKE_AUDIO_STOP_SONG,
    FAKE_AUDIO_SWITCH_SONG,
    FAKE_AUDIO_RESTART_MUSIC,
    FAKE_AUDIO_FADE_SONG,
    FAKE_AUDIO_RESET_EFFECTS,
    FAKE_AUDIO_PLAY_EFFECT,
    FAKE_AUDIO_UPDATE_EFFECTS,
    FAKE_AUDIO_PLAY_EFFECT_NOW,
} FAKE_AUDIO_KIND;

typedef struct {
    FAKE_AUDIO_KIND kind;
    // The song, speed, toggle or effect the call took; 0 for none.
    int16_t value;
} FAKE_AUDIO_CALL;

typedef struct {
    bool music_on;
    bool song_faded;
    uint16_t song_measure;
    FAKE_AUDIO_CALL calls[FAKE_AUDIO_MAX_CALLS];
    size_t count;
} FAKE_AUDIO;

extern FAKE_AUDIO fake_Audio;

// Clears fake_Audio: music off, the song not faded, measure 0, no calls.
void FakeAudio_Reset(void);

// Returns how many logged calls are of kind and took value, or any value
// for FAKE_AUDIO_ANY.
size_t FakeAudio_Count(FAKE_AUDIO_KIND kind, int16_t value);

// Returns the value of the nth logged call of kind, or -1 past the last.
int16_t FakeAudio_GetValue(FAKE_AUDIO_KIND kind, size_t n);
