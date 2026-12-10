#pragma once

#include "th05/assets/loaders/scripts.h"
#include "th05/shot_pool.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's 32 stage enemies and their STD bytecode of 59 opcodes, and
// lets enemies that shots can hit recharge the dream gauge. Keeps the
// original's quirks: the turn opcodes 7 and 8 take their drift form from
// the low byte of the new Y velocity rather than from the opcode, so each
// may run with the other's operands and length; opcode 31 repeats 22, 51
// repeats 50, and 54 moves on without the first-frame velocity of 3; a
// subtype skip adds its distance in 8 bits; and an enemy that its script
// removes still takes the collision and shot tests of that frame.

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

// Adds the first free slot. Requires a registered script and item wire byte
// 0..6, 0xfe for none or 0xff for the next automatic drop. Randomizes X
// equal to 999*16, then Y equal to 999*16, only after allocation. Retains
// the slot's other bullet template fields. A full pool consumes no
// randomness.
void EnemyPool_Add(
    uint8_t script, MATH16_VECTOR origin, uint8_t item, uint8_t subtype);

// Runs each complete VM and its synchronous actor calls in slot order, then
// raises the dream gauge by one on frames that are a multiple of its
// interval, while any enemy was targetable. Resets homing to
// (-15984,-15984), then targets the lowest damageable enemy on the
// playfield; preserves incoming hit. bomb and frame go to ShotPool_Hit;
// frame is the stage frame. Errors preserve preceding effects and permit
// only End afterward. Rejects unknown and truncated instructions before
// executing them, and detects nonyielding control cycles.
RESULT EnemyPool_Update(
    MATH16_VECTOR player, const SHOT_BOMB *bomb, uint16_t frame,
    MATH16_VECTOR *homing, bool *player_hit);

// Marks 32 by 32 boxes at the previous positions of all but free and
// first-frame enemies.
void EnemyPool_Invalidate(void);

// Borrows the current global image bindings for this call. Advances source
// cels before current-position clipping and clears damage only after its
// white draw. Fails at a zero animation divisor or unregistered image,
// retaining preceding draws/mutations and permitting only End afterward.
RESULT EnemyPool_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], bool scroll_active);
