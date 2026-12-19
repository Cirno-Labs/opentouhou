#pragma once

#include "th09/buttons.h"
#include "th09/settings.h"

#include "core/base/result.h"

#include <stdint.h>

// Raised once at startup, before the start state applies; data is the
// START_STATE, which a subscriber may change.
#define GAME_EVENT_START "game/start"

// Holds the startup RNG seed, calendar date and settings.
typedef struct {
    uint16_t rng_seed;
    uint32_t date; // YYYYMMDD, sampled outside ticks
    SETTINGS settings;
} START_STATE;

RESULT Game_Init(void);

// Runs one tick with the players' samples: the update chain, which reads
// the three inputs first, then the draw chain. A reset tears the game down
// and starts it again from boot. Returns false when the game quits.
bool Game_Tick(const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT]);
void Game_Shutdown(void);
