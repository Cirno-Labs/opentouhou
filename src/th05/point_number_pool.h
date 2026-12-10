#pragma once

#include "pc98/zun/math16.h"

// Runs MAIN's point numbers: the values that rise from collected items and
// defeated enemies, in 200 white and 80 yellow ring slots.

// Starts a fresh MAIN process's pool, ring cursors and draw list.
void PointNumberPool_Begin(void);

// Stops the pool and clears every number.
void PointNumberPool_End(void);

// Clears the pool while retaining the ring cursors and cached draw list.
void PointNumberPool_ResetStage(void);

// Resets both allocation cursors without changing the pool or draw list.
void PointNumberPool_ResetCursors(void);

// Overwrites the next white or yellow ring slot with five digits of points
// and their drawn width. Retains previous Y and leaves the cached draw list
// unchanged.
void PointNumberPool_Add(MATH16_VECTOR center, uint16_t points, bool yellow);

// Moves every alive number, rising after 24 frames, removes it above the
// playfield or after 36 frames, and rebuilds the cached draw list.
void PointNumberPool_Update(void);

// Invalidates every nonfree slot around its previous position, including
// removals.
void PointNumberPool_Invalidate(void);

// Draws the cached list centered on each number's X, white numbers before
// yellow ones. Uses the current scroll line when active, including
// overwritten slots. Update the list after clearing the pool and before
// drawing it.
void PointNumberPool_Draw(bool scroll_active);
