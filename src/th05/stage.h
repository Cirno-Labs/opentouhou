#pragma once

#include "th05/assets/loaders/scripts.h"

// Runs the STD wave schedule: each wave adds its enemies on the stage
// frame it names. Keeps the original's quirks: waves match by equality
// only, one per frame, without catch-up or sorting, and a wave that comes
// due while a midboss is active is consumed without its enemies.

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

// Reports whether waves remain. The original drops its whole STD runner,
// the midboss start check with it, once the last wave is admitted.
bool Stage_IsActive(void);

// Admits the next wave when its frame equals frame. The original checks the
// midboss's start frame first, so midboss_active is the state after that
// check. Retains a separate far-scheduler data borrow after
// DropStageScripts; the real boss handoff must Stop it at the original call
// point.
void Stage_Update(uint16_t frame, bool midboss_active);
