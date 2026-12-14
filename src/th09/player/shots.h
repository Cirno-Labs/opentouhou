#pragma once

#include "th09/player/shot_type.h"

// Gathers the characters' shot callbacks, which the shot types name by
// index.

// The callbacks by index; index 0 and the ones that no character fills
// are nullptr, which fires a shot on its frame and moves it straight.
typedef struct {
    SHOT_FIRE fire[SHOT_FIRE_COUNT];
    SHOT_UPDATE update[SHOT_UPDATE_COUNT];
    SHOT_DRAW draw[SHOT_DRAW_COUNT];
    SHOT_HIT hit[SHOT_HIT_COUNT];
} SHOT_CALLBACKS;

// Fills out with the callbacks of every character. A shot type may name
// the callbacks of another character than its own.
void Player_GatherShotCallbacks(SHOT_CALLBACKS *out);
