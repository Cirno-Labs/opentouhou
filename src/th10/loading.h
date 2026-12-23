#pragma once

// Loads what the whole program uses, in one go where the original loads
// in a thread, and shows the loading screen: sig.anm's sprite and the
// loading text of ascii.anm.

#include "core/base/result.h"

#include <stdint.h>

// Loads sig.anm, the ascii files (ascii.h), text.anm, the sounds
// (sound.h), front.anm, bullet.anm and scoreth10.dat (th10/progress), in
// the original's order, and adds
// the calc element (priority 3) and the draw element (priority 2).
RESULT Loading_Register(void);

// Tells whether the calc element ran: it lets the ascii elements run and
// asks for the title.
bool Loading_IsDone(void);

// Returns the frames that the draw element ran. The title waits for 300.
int32_t Loading_GetFrames(void);
