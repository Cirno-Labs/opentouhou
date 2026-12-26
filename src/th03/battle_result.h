#pragma once

// Owns result statistics and the draw-paced winner bonus.

#include "th03/assets/loaders/font_assets.h"
#include "th03/session.h"

// Resets the result for a new battle; round retries keep the snapshot.
void BattleResult_Init(void);

// Samples the winner's records at result frame one and awards the bonus.
void BattleResult_Draw(
    const FONTS_TEXT labels[9], const TEXT_GLYPH gaiji[256],
    const SESSION *session, uint8_t winner, uint16_t result_frame);
