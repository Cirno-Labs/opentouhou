#pragma once

#include "th01/assets/loaders/sprites.h"
#include "th01/assets/loaders/stage_data.h"

#include "core/vfs.h"

#define STAGE_GROUP_COUNT 7

typedef struct {
    STAGE_DATA layouts;
    uint8_t id;
    char background[8];
    char music[8];
} STAGE_GROUP;

// Clears the selected group for a new gameplay session.
void StageGroup_Init(void);

// Loads the five layouts of group 0..6 into the caller's grouped allocator;
// LoadReader keeps its reader open, Load opens and closes STAGE{id}.DAT.
// Keep the descriptor and its allocator alive while selected or cached.
RESULT StageGroup_LoadReader(
    READER *reader, uint8_t id, const ALLOCATOR *allocator, STAGE_GROUP *out);
RESULT StageGroup_Load(
    VFS *vfs, uint8_t id, const ALLOCATOR *allocator, STAGE_GROUP *out);

// Selects a loaded group's layouts and graphics and music names, without
// reading files or resetting actors.
void StageGroup_Activate(const STAGE_GROUP *group);

// Initializes prepared stage objects from the selected group layouts.
void StageGroup_BeginStage(
    int16_t stage_id, bool first_in_group, const PTN *sprites);
