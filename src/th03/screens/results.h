#pragma once

// Owns result statistics and the draw-paced winner bonus.

#include "th03/assets/battle.h"
#include "th03/session.h"

// Starts a MAIN lifetime, keeping the result snapshot across round retries.
void Results_Init(void);

// Samples the winner's records strictly at result frame one, draws the
// current bonus and awards its next step before the later Score draw.
void Results_Draw(
    const BATTLE_ASSETS *assets, const SESSION *session, uint8_t winner,
    uint16_t result_frame);
