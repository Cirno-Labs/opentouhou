#pragma once

#include "th04/assets/loaders/scripts.h"
#include "th04/assets/loaders/sprite_assets.h"

#include "pc98/zun/math16.h"

typedef struct {
    uint16_t gone;
    uint16_t killed;
} ENEMY_POOL;

extern const ENEMY_POOL *const g_EnemyPool;

// Starts fresh MAIN pool and counters for effective rank 0..4.
void EnemyPool_Begin(uint8_t rank);
void EnemyPool_End(void);

// Binds validated scripts without clearing the pool or counters. Borrows
// bytes until replacement, ReleaseStageScripts or End. ResetPool must run
// before updating old slots against a replacement stage binding.
void EnemyPool_StartStage(const STAGE_SCRIPT *script);
void EnemyPool_ResetPool(void);

// Drops bytecode-read authority while retaining metadata, slots and counters.
// A subsequent ordinary VM fetch fails; free, killed and kill-animation
// updates remain valid. Bounded stock-stage checks do not prove that every
// possible player trajectory has no ordinary enemies at the release point.
void EnemyPool_ReleaseStageScripts(void);

// Adds the first free slot. Requires a registered script and item wire byte
// 0..6 or 0xff. Randomizes coordinates equal to 999*16 only after allocation.
// Retains unspecified slot fields. A full pool consumes no randomness.
void EnemyPool_Add(uint8_t script, MATH16_VECTOR origin, uint8_t item);

// Runs each complete VM and its synchronous actor calls in slot order.
// Resets homing to (-15984,-15984) and preserves incoming hit. Commit both
// outputs immediately on return, before any later actor. Errors preserve
// preceding effects and permit only End afterward. Rejects unknown/truncated
// instructions and unowned targets before executing that instruction.
// Detects nonyielding control cycles without an instruction-count budget.
RESULT EnemyPool_Update(
    MATH16_VECTOR player, bool bombing, uint16_t frame, MATH16_VECTOR *homing,
    bool *player_hit);
void EnemyPool_Invalidate(void);

// Borrows the current global image bindings for this call. Advances source
// cels before current-position clipping and clears damage only after its
// white draw. Fails at a zero animation divisor or unregistered image,
// retaining preceding draws/mutations and permitting only End afterward.
RESULT EnemyPool_Draw(const PATTERN_IMAGE patterns[256], bool scroll_active);
