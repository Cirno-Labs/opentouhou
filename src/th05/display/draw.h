#pragma once

#include "core/base/types.h"

// The game's own drawing primitives: curve bullet cels and the GRCG tile
// fills of boss backdrops and Mima's bomb. Patterns, sprites, fills, text,
// the shot laser and the compiled masks come from the shared pattern,
// sprite, GRCG, text effect, shot laser and stock sprite modules.

// Draws a curve bullet: a top-down 32 by 32 one-bit cel shifted within its
// first byte, so each row covers five bytes. Requires top 0..399. Takes
// unsigned X/8, rolls rows past 400 once and leaves the fifth byte's carry in
// the next row or the hidden tail. Uses the low four color bits.
void Draw_CurveBullet(
    const uint8_t bytes[128], int16_t left, int16_t top, uint8_t color);

// Fills count rows from top across the 384-pixel playfield at X32, in
// whole bytes as the GRCG tile mode stores them. Requires count >= 1 and
// rows within 0..399; does not roll.
void Draw_BackdropRows(int16_t top, uint16_t count, uint8_t color);

// Fills one 48-row band of Mima's bomb from top: X32..207 and X240..415,
// leaving the 32-pixel gap between them. Requires rows within 0..399.
void Draw_Band(int16_t top, uint8_t color);
