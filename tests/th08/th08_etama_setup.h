#pragma once

// Stands in for etama.anm in tests: sprites and scripts at the numbers that
// the bullet and item pools use, without a data file.

#include <stdint.h>

// The sprites from EFFECT_FIRST_SCRIPT: 16 each 8, 16, 32 and 64 high, then
// 16 high ones up to the item markers. The flying scripts of the bullet
// types show a sprite as high as the type's size class needs and run for
// 1000 frames, the spawn scripts end at frame 2 and the fade scripts at 4;
// the item and laser scripts show a 16 high sprite for 1000 frames.
void EtamaSetup_Install(void);
