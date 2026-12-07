#pragma once

#include "th01/assets/loaders/sprite_assets.h"
#include "th01/display/video.h"

// Draws a full PTN image (quarter -1) or quarter 0..3 in reading order,
// with left rounded down to eight; erase restores page 1 to page 0.
// Horizontal overshoot wraps across rows as in linear planar VRAM.
void Sprite_PtnPut(
    const PTN *sprites, int32_t image, int32_t quarter, int16_t left,
    int16_t top);
void Sprite_PtnErase(
    const PTN *sprites, int32_t image, int32_t quarter, int16_t left,
    int16_t top);

// Restores page 1 to page 0 in 16-pixel word groups. Requires a positive size.
// Wraps at the 32768-byte plane boundary, as the original's EGC does.
void Sprite_Restore16(int16_t left, int16_t top, int16_t width, int16_t height);

// Restores each row from page 1 to page 0 at a sine-displaced X.
// Requires a nonzero wavelength and a positive width.
void Sprite_RestoreWave(
    int16_t left, int16_t top, int16_t wavelength, int16_t amplitude,
    int16_t phase, int16_t width, int16_t height);

// Draws player BOS coverage on page 0, masking colors outside coverage.
void Sprite_PlayerPut(
    const BOS *sprites, int32_t image, int16_t left, int16_t top);
void Sprite_PlayerErase(
    const BOS *sprites, int32_t image, int16_t left, int16_t top);

// Restores the old coverage the new image misses, then puts the new image.
// Requires width at most 64 and a byte-column move of -1, 0 or 1.
// Keeps the original optimizer's mask and left-edge quirks.
void Sprite_PlayerOverlap(
    const BOS *sprites, int32_t put_image, int32_t erase_image,
    int16_t put_left, int16_t put_top, int16_t erase_left, int16_t erase_top);

// Draws pellet image 0..2 in color 7 on the drawing page.
void Sprite_PelletPut(
    const PELLET_ASSETS *assets, int16_t left, int16_t top, int16_t image);

// Draws or restores 16 by 16 delay cloud 0 or 1, with X rounded down to 8.
void Sprite_PelletCloud(
    const PELLET_ASSETS *assets, int16_t left, int16_t top, int16_t image,
    bool restore);
