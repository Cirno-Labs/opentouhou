#pragma once

// Loads the effects' sprites, bullet.anm, as the original's effect manager
// does. Effects are ANM scripts that the stage modules start themselves.

#include "core/base/result.h"

#define EFFECT_POOL_SLOT 7

// Loads bullet.anm into EFFECT_POOL_SLOT, unless it is there already. The
// port keeps only this load of the manager: its two elements do nothing
// and its spawn of an effect kind has no caller.
RESULT EffectPool_Register(void);
