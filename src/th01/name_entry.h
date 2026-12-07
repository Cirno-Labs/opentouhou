#pragma once

// The name entry of a run: inserts its score into the high scores and edits
// the name on Game Over or the results screen.

#include "th01/assets/loaders/name_entry.h"
#include "th01/assets/loaders/saves.h"
#include "th01/display/colors.h"
#include "th01/input.h"
#include "th01/wait.h"

typedef enum {
    NAME_ENTRY_GAMEOVER,
    NAME_ENTRY_ENDING,
} NAME_ENTRY_CONTEXT;

// Starts name entry for Game Over or the results screen.
// Completion queues a save; drain it with HighScores_FlushSaves at the tick
// end.
void NameEntry_Begin(
    const NAME_ENTRY_ASSETS *assets, NAME_ENTRY_CONTEXT context,
    int32_t difficulty, const HIGH_SCORE *entry);

// Runs one host tick. Returns true after name entry completes.
bool NameEntry_Tick(const INPUT_SAMPLE *input);

// Applies one already-sensed source input, in direction/shot/strike order.
// Returns true for Enter. Exposed for exhaustive grid and input checks.
bool NameEntry_OnInput(void);

// Ends the name entry that NameEntry_Begin started and drops its assets.
void NameEntry_End(void);
