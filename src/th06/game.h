#pragma once

#include "th06/buttons.h"

#include "core/base/result.h"
#include "stg/chain.h"
#include "stg/rng.h"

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
