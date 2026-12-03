#pragma once

#include "th06/buttons.h"
#include "th06/settings.h"

#include "core/base/result.h"
#include "stg/chain.h"
#include "stg/rng.h"

#include <stdint.h>

// Raised once at startup, before the start state applies; data is the
// START_STATE, which a subscriber may change.
#define GAME_EVENT_START "game/start"

// Holds what the game starts with: the gameplay RNG seed and the settings.
typedef struct {
    uint16_t rng_seed;
    SETTINGS settings;
} START_STATE;

// Draws all of the gameplay randomness.
extern RNG g_Rng;
// Set by Game_Tick to the input the current tick runs with.
extern BUTTONS_SAMPLE g_Input;

RESULT Game_Init(void);

// Runs one tick with input: the draw chain, then the update chain. A
// reset tears the game down and starts it again from boot. Returns false
// when the game quits.
bool Game_Tick(const BUTTONS_SAMPLE *input);
void Game_Shutdown(void);
