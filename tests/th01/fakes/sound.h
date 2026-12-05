#pragma once

// A fake th01/sound.c: each call is logged, and fake_Sound keeps the last
// effect and song the test can read back.

#include "th01/sound.h"

typedef struct {
    SOUND_EFFECT effect;
    size_t song;
} FAKE_SOUND;

extern FAKE_SOUND fake_Sound;
