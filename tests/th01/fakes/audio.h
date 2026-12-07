#pragma once

// A fake th01/audio.c: every call logs and Audio_InitDriver returns OK.
// fake_Audio keeps the last effect and counts the forced starts, fades and
// stops with the song last started; the gated song calls only log. g_Music
// shows a zeroed MUSIC. A test clears fake_Audio itself.

#include "th01/audio.h"

#include <stddef.h>

typedef struct {
    SOUND_EFFECT effect;
    MUSIC_ID song;
    int plays;
    int fades;
    int stops;
} FAKE_AUDIO;

extern FAKE_AUDIO fake_Audio;
