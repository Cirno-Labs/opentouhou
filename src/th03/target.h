#pragma once

// Shares the formation marker between CPU aiming and character targeting.
// A dodge that does not select a target retains the previous marker.

#include "pc98/zun/math16.h"

void Target_Init(void);

// Selects an enemy target, or the already transformed boss point when
// nonnull. Boss targets bypass enemy clipping and use marker 254.
MATH16_VECTOR Target_Select(uint8_t player, const MATH16_VECTOR *boss);

// Returns the current formation index or sentinel and clears it to zero.
uint8_t Target_TakeFormation(void);
