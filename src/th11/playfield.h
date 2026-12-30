#pragma once

#include "core/math/mat4.h"
#include "core/math/vec.h"

// Owns the fixed play area, player movement area and play-area viewport.
// Converts centered play coordinates to and from screen pixels.

typedef struct {
    float x;
    float y;
    float width;
    float height;
} PLAY_RECT;

typedef struct {
    PLAY_RECT area;
    PLAY_RECT player_area;
    VIEWPORT viewport;
} PLAYFIELD;

extern const PLAYFIELD *const g_Playfield;

// Adds the screen origin (224, 16), keeping the source's double additions.
VEC3 Playfield_ToScreen(VEC3 pos);

// Subtracts the screen origin (224, 16), preserving Z.
VEC3 Playfield_FromScreen(VEC3 pos);
