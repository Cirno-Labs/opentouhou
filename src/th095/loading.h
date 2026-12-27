#pragma once

// Shows the loading screen, the three sprites of nowloading.anm, and loads
// what the whole program uses, in one go where the original loads in a
// thread.

#include "core/base/result.h"

// Loads nowloading.anm and starts its sprites at (500, 440), then loads
// text.anm and registers the ascii elements (ascii.h), in that order.
RESULT Loading_Register(void);

// Sends interrupt 1 to the loading sprites, which fades them out, and
// forgets their ids: the title does it once its files have loaded. Does
// nothing after the first call.
void Loading_StopSprites(void);
