#pragma once

#include "core/vfs.h"
#include "pc98/zun/math16.h"

// The glyphs that point numbers are drawn with.
typedef struct {
    // The digits 0 to 9, then the two halves of the times-two mark. Each
    // glyph is eight rows of eight pixels, bit 7 leftmost.
    uint8_t digits[12][8];
} POINT_NUMBER_ASSETS;

// Loads the glyphs from the built-in pointnum.bmp, with the translation's
// image of it applied.
RESULT PointNumberPool_Load(VFS *files, POINT_NUMBER_ASSETS *out);

// Starts a fresh MAIN process's pool, ring cursors and draw list. Borrows
// assets until End.
void PointNumberPool_Begin(const POINT_NUMBER_ASSETS *assets);
void PointNumberPool_End(void);

// Clears the pool while retaining the ring cursors and cached draw list.
void PointNumberPool_ResetStage(void);

// Resets both allocation cursors without changing the pool or draw list.
void PointNumberPool_ResetCursors(void);

// Overwrites the next white or yellow ring slot. Requires 1..11999 points;
// values 10000..11999 use multiplier glyphs as their leading digit.
// Retains previous Y and leaves the cached draw list unchanged.
void PointNumberPool_Add(
    MATH16_VECTOR center, uint16_t points, bool yellow, bool times_two);

void PointNumberPool_Update(void);
void PointNumberPool_Invalidate(void);

// Draws the cached list and records widths for subsequent invalidation.
// Requires nonzero, bounded digits in each cached slot. Update the list
// after clearing the pool and before drawing it.
void PointNumberPool_Draw(bool scroll_active);
