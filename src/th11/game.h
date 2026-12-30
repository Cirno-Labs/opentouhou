#pragma once

#include "th11/buttons.h"
#include "th11/settings.h"

#include "core/base/result.h"

#include <stdint.h>

// Owns startup and the update/draw tick of the game. The host provides
// input and the startup seeds; the simulation does not read a clock.

// Raised before startup seeds and settings apply; data is START_STATE.
#define GAME_EVENT_START "game/start"

// Bound only the live tick's calculation chain, excluding reset/exit cleanup.
// Both carry no data. CHAIN_EVENT_CALC_END can recur within this scope
// when the chain restarts; GAME_EVENT_CALC_END closes it once.
#define GAME_EVENT_CALC_START "game/calc_start"
#define GAME_EVENT_CALC_END "game/calc_end"

// Raised before application reset; data is nullptr.
#define GAME_EVENT_RESET "game/reset"

typedef struct {
    uint16_t rng_seed;
    uint16_t effect_rng_seed;
    SETTINGS settings;
} START_STATE;

RESULT Game_Init(void);

// Runs the update chain before the draw chain. Returns false on quit.
bool Game_Tick(const BUTTONS_SAMPLE *input);

void Game_Shutdown(void);
