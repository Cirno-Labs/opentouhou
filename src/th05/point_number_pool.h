#pragma once

#include "core/vfs.h"
#include "pc98/zun/math16.h"

// Runs MAIN's point numbers: the values that rise from collected items and
// defeated enemies, in 200 white and 80 yellow ring slots.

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

// Stops the pool and clears every number.
void PointNumberPool_End(void);

// Clears the pool while retaining the ring cursors and cached draw list.
void PointNumberPool_ResetStage(void);

// Resets both allocation cursors without changing the pool or draw list.
void PointNumberPool_ResetCursors(void);

// Overwrites the next white or yellow ring slot with five digits of
// points and their drawn width.
void PointNumberPool_Add(MATH16_VECTOR center, uint16_t points, bool yellow);

// Moves every alive number, rising after 24 frames, removes it above the
// playfield or after 36 frames, and rebuilds the cached draw list.
void PointNumberPool_Update(void);

// Invalidates every nonfree slot around its previous position, including
// removals.
void PointNumberPool_Invalidate(void);

// Draws the cached list centered on each number's X, white numbers before
// yellow ones.
void PointNumberPool_Draw(bool scroll_active);
