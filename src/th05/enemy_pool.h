#pragma once

#include "th05/assets/loaders/scripts.h"
#include "th05/shot_pool.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's 32 stage enemies and their STD bytecode of 59 opcodes, and
// lets enemies that shots can hit recharge the dream gauge.

// The enemies that left: killed or clipped, and those of them killed.
typedef struct {
    uint16_t gone;
    uint16_t killed;
} ENEMY_POOL;

// The pool's counters, valid between Begin and End.
extern const ENEMY_POOL *const g_EnemyPool;

// Starts a fresh pool and fresh counters for rank 0..4, 4 being Extra.
// Borrows Session for the stage number until End.
void EnemyPool_Begin(uint8_t rank);
void EnemyPool_End(void);

// Binds validated scripts without clearing the pool or counters. Borrows
// bytes until replacement, DropStageScripts or End. ResetPool must run
// before updating old slots against a replacement stage binding.
void EnemyPool_StartStage(const STAGE_SCRIPT *script);

// Clears all 32 slots, retaining counters and the binding.
void EnemyPool_ResetPool(void);

// Drops bytecode-read authority while retaining metadata, slots and counters.
// A subsequent ordinary VM fetch fails; free, killed and kill-animation
// updates remain valid.
void EnemyPool_DropStageScripts(void);

// Adds the first free slot. Requires a registered script and item wire
// byte 0..6, 0xfe for none or 0xff for the next automatic drop.
// After allocation, an X of 999*16 is randomized, then a Y of 999*16.
void EnemyPool_Add(
    uint8_t script, MATH16_VECTOR origin, uint8_t item, uint8_t subtype);

// Runs each VM and its actor calls in slot order, then raises the dream
// gauge by one on frames that are a multiple of its interval while any
// enemy was targetable. Resets homing to (-15984,-15984), then targets
// the lowest damageable enemy on the playfield; keeps the incoming hit. bomb
// and frame go to ShotPool_Hit; frame is the stage frame. After an error
// only End may follow. Unknown and truncated instructions and control
// cycles that never yield fail before they run.
RESULT EnemyPool_Update(
    MATH16_VECTOR player, const SHOT_BOMB *bomb, uint16_t frame,
    MATH16_VECTOR *homing, bool *player_hit);

// Marks 32 by 32 boxes at the previous positions of all but free and
// first-frame enemies.
void EnemyPool_Invalidate(void);

// Borrows the current global image bindings for this call.
RESULT EnemyPool_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], bool scroll_active);
