#pragma once

#include "th01/assets/loaders/sprites.h"

#include "core/vfs/types.h"
#include "pc98/zun/pi.h"

typedef enum {
    BOSS_NONE,
    BOSS_SINGYOKU,
    BOSS_YUUGENMAGAN,
    BOSS_MIMA,
    BOSS_KIKURI,
    BOSS_ELIS,
    BOSS_SARIEL,
    BOSS_KONNGARA,
    BOSS_COUNT,
} BOSS;

typedef struct {
    int16_t hp;
    int16_t frame;
    int8_t phase;
} BOSS_STATE;

// Raised after the active boss sets its HP, at setup and on resume; data is
// the int16_t HP, which a subscriber may change.
#define BOSS_EVENT_SETUP "boss/setup"

// Points to the active boss's own state, selected by its setup. The actor
// retains and writes this storage across fights. Boss_Init clears the
// selection.
extern const BOSS_STATE *const *const g_Boss;

// Clears the active boss selection for a new gameplay run.
void Boss_Init(void);

// Selects the active boss by its own state.
void Boss_Select(BOSS_STATE *state);

// Clears the active boss selection, for a stage that has no boss.
void Boss_Deselect(void);

// Raises BOSS_EVENT_SETUP with the active boss's HP.
void Boss_AnnounceSetup(void);

// Returns the value for the session difficulty, or normal for an unknown one.
int16_t Boss_ByDifficulty(
    int16_t easy, int16_t normal, int16_t hard, int16_t lunatic);

// Loads the named BOS file.
RESULT Boss_LoadBos(
    VFS *vfs, const char *name, const ALLOCATOR *allocator, BOS *out);

// Loads the named PI image.
RESULT Boss_LoadBackground(
    VFS *vfs, const char *name, const ALLOCATOR *allocator, PI_IMAGE *out);
