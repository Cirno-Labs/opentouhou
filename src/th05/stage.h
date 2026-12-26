#pragma once

#include "th05/assets/loaders/scripts.h"

// Runs the STD wave schedule: each wave adds its enemies on the stage
// frame it names.

// Validates a nonempty schedule, then binds Enemies to the same script
// and starts its first wave. Requires active Enemies. Borrows immutable
// data until replacement or End; failure leaves the scheduler inactive.
RESULT Stage_Begin(const STAGE_SCRIPT *script);

// Drops only the scheduler borrow.
void Stage_End(void);

// Disables scheduling while retaining its cursor and data borrow.
void Stage_Stop(void);

// Reports whether waves remain.
bool Stage_IsActive(void);

// Admits the next wave when its frame equals frame: one per frame,
// without catch-up or sorting; a wave due while a midboss is active is
// dropped without its enemies. midboss_active is the state after the
// check of the midboss's start frame. Keeps a separate far-scheduler data
// borrow after DropStageScripts, which the boss handoff must Stop.
void Stage_Update(uint16_t frame, bool midboss_active);
