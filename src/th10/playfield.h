#pragma once

#include "core/math/mat4.h"
#include "core/math/vec.h"

// Holds the play area, the area the player moves in and the viewport that
// gameplay draws through. Play-area x is 0 at the middle of the area. The
// original compiles these in as constants, so they never change.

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

// Holds the area -192, 0, 384 x 448, the player area -184, 32, 368 x 400
// and the viewport 32, 16, 384 x 448, with depth 0 to 1.
extern const PLAYFIELD *const g_Playfield;

// Returns the screen position of pos in the play area: pos moved by 224,
// 16, as one addition per axis.
VEC3 Playfield_ToScreen(VEC3 pos);

// Returns the position in the play area of the screen position pos.
VEC3 Playfield_FromScreen(VEC3 pos);
