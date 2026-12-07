#pragma once

#include "pc98/zun/math16.h"

void PointNumberPool_Begin(void);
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
// Uses the current scroll line when active, including overwritten slots.
// Requires nonzero, bounded digits in each cached slot. Update the list
// after clearing the pool and before drawing it.
void PointNumberPool_Draw(bool scroll_active);
