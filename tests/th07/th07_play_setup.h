#pragma once

// Sets up th07 gameplay for tests: the real bullets, effects and enemies
// on test sprites, with the fakes of the modules around them cleared.

#include <stdint.h>

// The first sprites of each height in the test etama.anm.
#define PLAY_SETUP_SPRITE_8 0x200
#define PLAY_SETUP_SPRITE_16 0x210
#define PLAY_SETUP_SPRITE_32 0x220
#define PLAY_SETUP_SPRITE_64 0x230

// Writes and opens the data directory of case_name, seeds g_Random with seed,
// resets the game state and registers the bullets, effects and enemies.
// etama.anm holds 16 sprites each 8, 16, 32 and 64 high; the flying
// scripts of types 0, 1 to 6, 7 to 9 and 10 show the first sprite of each
// height. Every effect type runs a script that does not end. Returns the
// directory, valid until PlaySetup_TearDown.
const char *PlaySetup_SetUp(const char *case_name, uint16_t seed);

// Releases what PlaySetup_SetUp set up.
void PlaySetup_TearDown(void);
