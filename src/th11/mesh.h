#pragma once

#include "th11/anm.h"

#include "core/base/result.h"

// Deforms a screen-space grid drawn by text.anm sprites, one per pair of
// adjacent rows, for the stage and bomb backgrounds.

// Holds a grid of rows by columns points, each row running down the
// screen.
typedef struct MESH {
    int32_t rows;
    int32_t columns;
    // Holds the sprite that draws each pair of adjacent rows.
    ANM_ID *ids;
    ANM_VERTEX *vertices;
    // Holds the point that each vertex takes when the grid is refreshed.
    VEC3 *positions;
} MESH;

// Creates a grid of at least two rows and columns, spawning text.anm's
// script 81 on layer 27 for each pair of rows, or with alternate its
// script 82 on layer 28. A grid of two columns draws each pair as a quad.
// On failure, mesh is left empty.
RESULT Mesh_Create(MESH *mesh, int32_t rows, int32_t columns, bool alternate);

void Mesh_Destroy(MESH *mesh);

// Spreads the points evenly over the rectangle at x, y in play-area
// pixels, rows across and columns down, and resets colors and texture
// coordinates.
void Mesh_Reset(MESH *mesh, float x, float y, float width, float height);
