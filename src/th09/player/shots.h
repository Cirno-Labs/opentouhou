#pragma once

#include "th09/player/shot_type.h"

// Holds the characters' shot callbacks, which the shot types name by
// index.

// The callbacks by index; index 0 and the ones the
// characters do not fill yet are nullptr, which fires a shot on its frame
// and moves it straight.
typedef struct {
    SHOT_FIRE fire[SHOT_FIRE_COUNT];
    SHOT_UPDATE update[SHOT_UPDATE_COUNT];
    SHOT_DRAW draw[SHOT_DRAW_COUNT];
    SHOT_HIT hit[SHOT_HIT_COUNT];
} SHOT_CALLBACKS;

extern const SHOT_CALLBACKS g_ShotCallbacks;
