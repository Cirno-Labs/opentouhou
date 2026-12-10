#pragma once

#include "core/base/types.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

// The game's own drawing primitives: Pi pictures, curve bullet cels, the
// GRCG tile fills of boss backdrops and Mima's bomb, and packed pattern
// masks.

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

// Paints one packed source plane in a color through the super kernel.
// Requires image < count and plane 0..4. Rolls at row 400 when roll is set,
// requiring top -255..399 without normalizing negative rows.
// Nonrolling draws retain unsigned WORD X/8, WORD row addresses and
// physical plane aliases, including hidden page tails. Plane zero paints
// raw alpha without reading color planes.
// Uses the low four color bits.
void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *bank, uint16_t image, int16_t left, int16_t top,
    uint8_t plane, uint8_t color, bool roll);

// Copies indexed Pi pixels with byte-aligned X and rolling physical Y.
void Draw_Picture(const PI_IMAGE *picture, int16_t left, int16_t top);

// Draw_Picture through the dissolve mask cel 0..3 of the picture masks,
// whose rows repeat every four rows from the picture's first; pixels
// outside the mask keep VRAM.
void Draw_MaskedPicture(
    const PI_IMAGE *picture, int16_t left, int16_t top, uint8_t cel);
