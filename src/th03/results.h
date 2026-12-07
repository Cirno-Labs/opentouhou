#pragma once

// Owns result statistics and the draw-paced winner bonus.

#include "th03/assets/loaders/font_assets.h"
#include "th03/session.h"

// Resets the results for a new battle; round retries keep the snapshot.
void Results_Init(void);

// Samples the winner's records strictly at result frame one, draws the
// current bonus and awards its next step before the later Score draw.
void Results_Draw(
    const FONTS_TEXT labels[9], const TEXT_GLYPH gaiji[256],
    const SESSION *session, uint8_t winner, uint16_t result_frame);
