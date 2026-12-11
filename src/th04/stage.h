#pragma once

#include "th04/assets/loaders/scripts.h"

// Runs the STD wave schedule: each wave adds its enemies on the stage frame
// it names.

// Validates a nonempty schedule, then binds Enemies to the same script and
// starts its first wave. Requires active Enemies. Borrows immutable data
// until replacement or End; failure leaves the scheduler inactive. Does not
// clear the enemy pool. Leaves Scripts_LoadStage's representation unchanged.
RESULT Stage_Begin(const STAGE_SCRIPT *script);

// Drops only the scheduler borrow. Enemies retain their separate bytecode
// borrow until DropStageScripts, StartStage or End on that owner.
void Stage_End(void);

// Disables scheduling while retaining its cursor and data borrow.
void Stage_Stop(void);

// Admits one equality-matching wave per call, without catch-up or sorting.
// Consumes a wave while a midboss is active without adding its enemies.
// Retains a separate far-scheduler data borrow after DropStageScripts;
// the real boss/source handoff must Stop it at the original call point.
void Stage_Update(uint16_t frame, bool midboss_active);
