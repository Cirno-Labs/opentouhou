#pragma once

#include "th04/assets/loaders/sprite_assets.h"
#include "th04/session.h"

#include "pc98/zun/math16.h"

typedef struct {
    bool active;
} MIDBOSS;

extern const MIDBOSS *const g_Midboss;

void Midboss_Begin(void);
void Midboss_End(void);

// Disables dispatch and clears HP, retaining all other actor/pattern state.
void Midboss_Reset(void);

// Requires inactive dispatch. Installs only the source stage setup fields,
// retaining unspecified state without an implicit Reset.
void Midboss_StartStage(STAGE stage);

// Stores zero without changing dispatch. Equality at wrapped frame zero
// can still activate the selected variant.
void Midboss_ClearStartFrame(void);

// Checks equality without catch-up. Null variants on Stages 5/6 still
// become active and invalidate at frame 60000.
void Midboss_Activate(uint16_t frame);

// Runs complete updates and synchronous real actor calls. Preserves incoming
// hit and homing except where the source writes them. Commit both outputs
// immediately on return, before any later actor. Errors retain preceding
// effects and permit only End afterward.
RESULT Midboss_Update(
    MATH16_VECTOR player, bool bombing, bool scroll_active, uint16_t frame,
    MATH16_VECTOR *homing, bool *player_hit);
void Midboss_Invalidate(void);

// Borrows current bindings for this call. Clears damage and advances the
// defeat angle at their original late draw points, including repeated calls.
// Reports missing patterns, an unowned Stage 2 sprite selection or a
// single-wrap row outside 0..399 at its actual use. Retains preceding
// mutations and permits only End afterward.
RESULT Midboss_Draw(
    const PATTERN_IMAGE patterns[256], uint16_t frame, bool scroll_active);
