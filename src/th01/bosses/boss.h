#pragma once

#include "th01/assets/loaders/sprites.h"
#include "th01/input.h"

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

// The world state a boss borrows for one call.
typedef struct {
    const PTN *miko;
    const PTN *stage;
    const INPUT_SAMPLE *raw;
    uint64_t host_tick;
} BOSS_CONTEXT;

// One boss's lifecycle, with its own assets that gameplay never reads.
// Optional operations are nullptr.
typedef struct {
    size_t assets_size;
    RESULT (*load_assets)(VFS *files, const ALLOCATOR *allocator, void *out);
    // Resets the boss state, before the first fight of a game.
    void (*init)(void);
    // Selects g_Boss and binds the assets.
    void (*setup)(const void *assets, const BOSS_CONTEXT *ctx);
    bool (*resume_setup)(const void *assets, const BOSS_CONTEXT *ctx);
    void (*begin_entrance)(const void *assets);
    bool (*resume_entrance)(const void *assets, const BOSS_CONTEXT *ctx);
    // Runs one battle call; false suspends the owning world.
    bool (*update)(const void *assets, const BOSS_CONTEXT *ctx);
    // The stage background, or nullptr for the stage group's.
    const PI_IMAGE *(*background)(const void *assets);
    // Runs when the stage objects have entered.
    void (*finish_entrance)(void);
    // Runs at the start of each life.
    void (*begin_life)(void);
    // Whether the first battle call runs at the start of each life.
    bool update_on_life_begin;
    // The battle music, or -1 for none started by gameplay.
    int8_t song;
} BOSS_STRATEGY;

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
    VFS *files, const char *name, const ALLOCATOR *allocator, BOS *out);

// Loads the named PI image.
RESULT Boss_LoadBackground(
    VFS *files, const char *name, const ALLOCATOR *allocator, PI_IMAGE *out);

extern const BOSS_STRATEGY g_BossSingyoku;
extern const BOSS_STRATEGY g_BossYuugenMagan;
extern const BOSS_STRATEGY g_BossMima;
extern const BOSS_STRATEGY g_BossKikuri;
extern const BOSS_STRATEGY g_BossElis;
extern const BOSS_STRATEGY g_BossSariel;
extern const BOSS_STRATEGY g_BossKonngara;

// Returns the lifecycle of a boss other than BOSS_NONE.
const BOSS_STRATEGY *Boss_GetStrategy(BOSS boss);
