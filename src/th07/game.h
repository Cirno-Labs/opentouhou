#pragma once

#include "th07/buttons.h"

#include "core/base/result.h"
#include "stg/chain.h"
#include "stg/rng.h"

// Draws all of the gameplay randomness.
extern RNG g_Rng;
// 1 for full speed, less while ECL slows the game.
extern float g_GameSpeed;
// The input used by the update chain.
extern BUTTONS_SAMPLE g_Input;

RESULT Game_Init(void);

// Runs the 30 update steps before the first draw at boot. Does nothing
// after boot. Returns the update chain's quit or reset request.
CHAIN_RUN Game_Warmup(const BUTTONS_SAMPLE *input);

// Runs one tick with input: the draw chain, then the update chain. A
// reset tears the game down and starts it again from boot. Returns false
// when the game quits.
bool Game_Tick(const BUTTONS_SAMPLE *input);
void Game_Shutdown(void);
