#pragma once

#include "th10/buttons.h"
#include "th10/settings.h"

#include "core/base/result.h"

#include <stdint.h>

// Raised once at startup, before the start state applies; data is the
// START_STATE, which a subscriber may change.
#define GAME_EVENT_START "game/start"

// Holds what the game starts with: the gameplay RNG seed and the settings.
typedef struct {
    uint16_t rng_seed;
    SETTINGS settings;
} START_STATE;

RESULT Game_Init(void);

// Runs one tick with input: the update chain, which reads the buttons
// first, then the draw chain. A reset tears the game down and starts it
// again from boot. Returns false when the game quits.
bool Game_Tick(const BUTTONS_SAMPLE *input);

// Saves the progress (Progress_Save), then tears the game down.
void Game_Shutdown(void);
