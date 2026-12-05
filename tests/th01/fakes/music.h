#pragma once

// A fake th01/music.c: every call logs, Music_Init returns OK, and
// fake_Music counts the plays, fades and stops and keeps the song last
// played. g_Music shows a zeroed MUSIC. A test clears fake_Music itself.

#include "th01/music.h"

#include <stddef.h>

typedef struct {
    size_t song;
    int plays;
    int fades;
    int stops;
} FAKE_MUSIC;

extern FAKE_MUSIC fake_Music;
