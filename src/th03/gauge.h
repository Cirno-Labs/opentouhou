#pragma once

// Owns shared Boss routing, attack levels and pending Gauge requests.

#include "core/base/types.h"

void Gauge_Init(void);

// Resets routing, current attacks and warnings at round start. Retains
// pending requests and panic history; levels are already tuned for the round.
void Gauge_BeginRound(const uint8_t levels[2], uint8_t boss_level);

// Requests a Boss attack/reversal or defensive Gauge attack from combo
// points. Returns true when the selected chain's charges must be cleared.
bool Gauge_CheckCombo(uint8_t player, uint16_t points);

// Reports an active Gauge attack in the destination field.
bool Gauge_BlocksTransfer(uint8_t player);
