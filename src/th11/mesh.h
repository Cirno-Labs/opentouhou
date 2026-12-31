#pragma once

#include "th11/anm.h"

#include "core/base/result.h"

// Owns a screen-space grid and its animation rows, borrowing text ANM slot 0.
// Publishes adjacent grid rows as strips when their actual VMs draw.

typedef struct MESH {
    int32_t rows;
    int32_t columns;
    ANM_ID *ids;
    ANM_VERTEX *vertices;
    VEC3 *positions;
} MESH;

// Creates at least two rows and columns in empty storage. Alternate rows use
// script 82/layer 28; ordinary rows use script 81/layer 27. Failure empties it.
// Two-column rows draw as quads; ordinary rows keep their script point count.
RESULT Mesh_Create(MESH *mesh, int32_t rows, int32_t columns, bool alternate);
void Mesh_Destroy(MESH *mesh);

// Resets positions, colors and UVs, then publishes them. X varies by row and
// Y by column. Input coordinates are relative to the play area.
void Mesh_Reset(MESH *mesh, float x, float y, float width, float height);
