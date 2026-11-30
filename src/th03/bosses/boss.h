#pragma once

// Owns the shared Boss fight, both character templates and retained patterns.

#include "th03/combat.h"

#include "core/gfx/types.h"

typedef struct {
    COMBAT_INPUT combat;
    const GFX_COLOR *palette;
    uint32_t frame;
} BOSS_INPUT;

// Starts a MAIN lifetime with zero-based character IDs 0..8.
void Boss_Init(const uint8_t characters[2]);

// Clears target visibility, retaining the fight, patterns and previous choice.
void Boss_BeginRound(void);

// Handles launch/reversal, advances one owner's fight and stamps collision.
void Boss_Update(uint8_t owner, RANDOM *random, const BOSS_INPUT *input);

// Returns the retained transformed target only while visible in this field.
const MATH16_VECTOR *Boss_GetTarget(uint8_t player);

// Draws from the owner's EX.PI and EN2.PI. Advances draw-owned animation,
// explosion rewards and routing after painting, once per actual draw.
void Boss_Draw(
    uint8_t owner, const PI_IMAGE *extra, const PI_IMAGE *frame,
    const BOSS_INPUT *input);
