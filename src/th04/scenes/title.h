#pragma once

#include "th04/assets/loaders/title.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Starts the slide, flash and raw-palette reveal on the shared wait clock.
// Borrows assets and clock until End. Demo entry preserves resident music.
void Title_Begin(const TITLE_ASSETS *assets, WAIT_CLOCK *clock, bool demo);

// Drains ready work until the next original wait or completion. Loads and
// starts OP at the flash only outside demos. Failure prevents further work.
RESULT Title_Update(bool *complete);
void Title_End(void);
