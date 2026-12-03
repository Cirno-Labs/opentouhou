#pragma once

#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE slides[6];
    PI_IMAGE background;
} TITLE_ASSETS;

// Loads the six title slides and OP1 background into the caller's OP arena.
// Leaves out empty on failure; the parent releases the arena and any partial
// allocations. The assets remain valid until the opening process ends.
RESULT Title_Load(VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *out);

// Starts the slide, flash and raw-palette reveal on the shared wait clock.
// Borrows assets and clock until End. Demo entry preserves resident music.
void Title_Begin(const TITLE_ASSETS *assets, WAIT_CLOCK *clock, bool demo);

// Drains ready work until the next original wait or completion. Loads and
// starts OP at the flash only outside demos. Failure prevents further work.
RESULT Title_Update(bool *complete);
void Title_End(void);
