#pragma once

#include "th02/scene.h"

typedef enum {
    BONUS_RANK,
    BONUS_PERFORMANCE,
    BONUS_BOMBS,
    BONUS_MISSES,
    BONUS_START_BOMBS,
    BONUS_START_LIVES,
    BONUS_EXTRA_CLEAR,
    BONUS_EXTRA_MISSES,
    BONUS_EXTRA_BOMBS,
    BONUS_EXTRA_TIME,
} BONUS_LABEL;

// Clears the bonus state, once at startup.
void Bonus_Init(void);

// Awards the stage-clear or Extra-clear bonus over gameplay and holds it
// on screen for its release/press waits. A stage then wipes into the next
// one and pops; Extra pops with the ending as the next stage.
extern const SCENE_STRATEGY g_SceneBonus;
