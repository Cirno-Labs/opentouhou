#pragma once

#include "th10/saves.h"

#include <stdint.h>

// Holds the records of scoreth10.dat (th10/saves) while the game runs. The
// title's menus read them through g_Progress to lock what is not reached.

typedef struct {
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT];
    SCORE_SETTINGS settings;
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Clears every record.
void Progress_Reset(void);

// Returns the record of character and shot type.
const SCORE_RECORD *Progress_GetRecord(int32_t character, int32_t shot_type);

// Returns whether any shot cleared the game, which opens Extra.
bool Progress_HasAnyClear(void);

// Records that track bgm played. Ignores a number past SCORE_BGM_COUNT.
void Progress_MarkBgmHeard(int32_t bgm);
