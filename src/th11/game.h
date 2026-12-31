#pragma once

#include "th11/buttons.h"
#include "th11/settings.h"

#include "core/base/result.h"

#include <stdint.h>

// Starts the game and runs its ticks. The host passes in the input, the
// clock and the start seeds; the simulation reads no clock of its own.

// Raised once at startup, before the start state applies; data is the
// START_STATE, which a subscriber may change.
#define GAME_EVENT_START "game/start"

// Raised around the calculation chain of each tick, with no data. A
// chain that restarts within the tick raises CHAIN_EVENT_CALC_END more
// than once, but GAME_EVENT_CALC_END only once. Neither is raised for
// the reset or quit that follows.
#define GAME_EVENT_CALC_START "game/calc_start"
#define GAME_EVENT_CALC_END "game/calc_end"

// Raised before the game resets; data is nullptr.
#define GAME_EVENT_RESET "game/reset"

// Holds what the game starts with: the two RNG seeds and the settings.
typedef struct {
    uint16_t rng_seed;
    uint16_t effect_rng_seed;
    SETTINGS settings;
} START_STATE;

RESULT Game_Init(void);

// Runs one tick with input: the update chain, which reads the buttons
// first, then the draw chain. Returns false when the game quits.
bool Game_Tick(const BUTTONS_SAMPLE *input);

// Saves the progress (Progress_Save), then tears the game down.
void Game_Shutdown(void);
