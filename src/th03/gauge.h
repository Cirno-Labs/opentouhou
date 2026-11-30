#pragma once

// Owns the nine Gauge patterns, attack levels and shared Boss routing.

#include "th03/bullets.h"

#include "core/gfx/types.h"

typedef struct {
    uint8_t count;
    bool reverse;
    BULLET_TYPE type;
} GAUGE_EXTRA_PATTERN;

// Starts a MAIN lifetime with zero-based character IDs 0..8.
void Gauge_Init(const uint8_t characters[2]);

// Resets routing, current attacks and warnings at round start. Retains
// pending requests and panic history; levels are already tuned for the round.
void Gauge_BeginRound(const uint8_t levels[2], uint8_t boss_level);

// Requests a Boss attack/reversal or defensive Gauge attack from combo
// points. Returns true when the selected chain's charges must be cleared.
bool Gauge_CheckCombo(uint8_t player, uint16_t points);

// Requests the attack selected by released charge >= 2048. Returns the
// remaining available gauge; a Boss request replaces it with 1024.
uint16_t Gauge_ReleaseCharge(
    uint8_t player, uint16_t charged, uint16_t available);

// Activates the pending request after its warning and clears the warning.
void Gauge_ActivatePending(uint8_t player);

// Advances both pellet and bullet callbacks in order. palette is the
// loaded enemy picture's immutable palette, used to restore field colors.
void Gauge_Update(
    uint8_t player, RANDOM *random, const COMBAT_FRAME *frame,
    uint8_t bullet_speed, const GFX_COLOR palette[16]);

// Supplies Kotohime Extra's current detonation pattern.
GAUGE_EXTRA_PATTERN Gauge_GetExtraPattern(uint8_t player);

// Reports an active Gauge attack in the destination field.
bool Gauge_BlocksTransfer(uint8_t player);
