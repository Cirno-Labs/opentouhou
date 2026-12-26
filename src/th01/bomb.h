#pragma once

#include "th01/assets/loaders/sprite_assets.h"
#include "th01/display/colors.h"
#include "th01/player.h"
#include "th01/wait.h"

#include "core/vfs.h"

typedef struct {
    GRC kuji[2];
} BOMB_ASSETS;

typedef enum {
    BOMB_UPDATE_WAIT,
    BOMB_UPDATE_RUNNING,
    BOMB_UPDATE_DONE,
} BOMB_UPDATE;

// Clears all state for a new gameplay session.
void Bomb_Init(void);

// Loads KUZI1.GRC and KUZI2.GRC; out is empty on failure.
RESULT Bomb_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, BOMB_ASSETS *out);
RESULT Bomb_ValidateAssets(const BOMB_ASSETS *assets);

// Begin sets invincibility and runs the bomb until done or a wait.
// Keep the assets stable while suspended; never Begin during a wait.
BOMB_UPDATE Bomb_BeginUpdate(
    const PTN *miko, const BOMB_ASSETS *assets, int16_t frame);

// Resume only after WAIT; polling before the next edge changes nothing.
BOMB_UPDATE Bomb_ResumeUpdate(void);
bool Bomb_DealsDamage(int16_t remaining_lives, uint32_t frame);
