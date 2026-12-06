#pragma once

#include "th01/assets/loaders/score_data.h"
#include "th01/display/draw.h"
#include "th01/display/palette.h"
#include "th01/input.h"
#include "th01/wait.h"

#include "core/text/font_rom.h"
#include "pc98/zun/pi.h"

typedef enum {
    SCORE_GAMEOVER,
    SCORE_ENDING,
} SCORE_CONTEXT;

typedef struct {
    PI_IMAGE gameover;
    DRAW_TEXT_FONT font;
} SCORE_ASSETS;

// Loads score lists, GAME_O.GRP and their static and imported glyphs from rom
// before ticks. Storage belongs to allocator and must outlive the score scene.
RESULT Score_LoadAssets(
    VFS *vfs, VFS *user_files, const FONT_ROM *rom, const ALLOCATOR *allocator,
    SCORE_ASSETS *out);

// Starts score registration for Game Over or the results screen.
// Completion queues a save; drain it with Score_FlushSaves at the tick end.
void Score_Begin(
    const SCORE_ASSETS *assets, SCORE_CONTEXT context, int32_t difficulty,
    const HIGH_SCORE *entry);

// Runs one host tick. Returns true after registration completes.
bool Score_Tick(const INPUT_SAMPLE *input);

// Applies one already-sensed source input, in direction/shot/strike order.
// Returns true for Enter. Exposed for exhaustive grid and input checks.
bool Score_OnInput(void);

// Ends the registration that Score_Begin started and drops its assets.
void Score_End(void);

// Copies the leader of the current difficulty's high score list into the
// live session.
void Score_SyncSession(void);

// Writes the queued score lists to user storage.
RESULT Score_FlushSaves(void);
