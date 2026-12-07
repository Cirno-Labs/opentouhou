#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
} SCORES_ASSETS;

// Loads HI01 into the caller's OP arena. Leaves out empty on failure;
// release the arena to discard partial allocations.
RESULT Scores_Load(VFS *files, const ALLOCATOR *allocator, SCORES_ASSETS *out);

// Borrows pictures, OP gaiji and the SCNUM/HI_M banks until End. Starts at
// configured_rank after the entry blackout. Requires OP's active Saves
// process and initialized sound, video and palette.
void Scores_Begin(
    const SCORES_ASSETS *assets, const PI_IMAGE *menu_background,
    const TEXT_GLYPH gaiji[256], const BFNT *numerals, const BFNT *labels,
    uint8_t configured_rank, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait or completion. Loads
// ranking sections through Saves; recreation may write the user score file.
// Preserves the sampled mask across both directional fades. Stops names at
// a NUL within their packed section and fails if none exists. Ignores sprite
// indices outside the twenty owned SUPER patterns. Requires End on failure.
RESULT Scores_Update(const INPUT_SAMPLE *sample, bool *complete);
void Scores_End(void);
