#pragma once

#include "th02/assets/sprites.h"

typedef enum {
    BOSS_MUSIC_START,
    BOSS_MUSIC_STOP,
    BOSS_MUSIC_FADE,
} BOSS_MUSIC_REQUEST;

typedef struct {
    // Starts the stage's boss music.
    void (*boss)(void *context);
    // Drives a boss's own mid-fight music change (Mima's form transition).
    void (*transition)(void *context, BOSS_MUSIC_REQUEST request);
    void *context;
} BOSS_MUSIC;
