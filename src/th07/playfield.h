#pragma once

#include "th07/anm.h"

#include "core/math/mat4.h"

// Holds the play area, the area the player moves in and the viewport that
// gameplay draws through.

// A rectangle in play-area pixels.
typedef struct {
    float x;
    float y;
    float width;
    float height;
} PLAY_RECT;

typedef struct {
    PLAY_RECT area;
    PLAY_RECT player_area; // where the player may move
    VIEWPORT viewport;
} PLAYFIELD;

extern const PLAYFIELD *const g_Playfield;

// Zeroes the playfield, then sets the area to 32, 16, 384 x 448 and the
// player area to 8, 16, 368 x 416.
void Playfield_Reset(void);

// Sets the area back to 32, 16, 384 x 448.
void Playfield_ResetArea(void);

// Sets the viewport from the area, with depth 0 to 1.
void Playfield_Update(void);

// Sets the viewport to the whole screen or to the area, keeping its depth.
void Playfield_SetViewport(bool whole_screen);

// Returns whether a box centered at x, y lies at least partly inside a
// 384 x 448 area. The original ignores the size of the area.
bool Playfield_IsInArea(float x, float y, float width, float height);

// Returns a draw on the play area view clipped to the viewport, blended
// between ticks.
ANM_DRAW Playfield_GetDraw(void);
