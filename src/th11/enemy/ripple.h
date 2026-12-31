#pragma once

#include "th11/mesh.h"

#include "core/math/vec.h"

// Holds the ripple that warps the screen around an enemy: a disc that
// grows to a limit, tinted toward its middle and swaying.
typedef struct {
    // Holds the grid that draws the ripple, empty while it has none.
    MESH mesh;
    // Holds the disc's radius in pixels.
    float radius;
    // Holds the radius at which the disc stops growing. The ripple runs
    // only while it is above zero.
    float limit;
    // Tints the middle of the disc. The tint fades to white at its edge.
    uint32_t color;
    // Holds the sway's angles across and down.
    VEC2 phase;
} ENEMY_RIPPLE;

// Replaces ripple with one that grows to limit, tinted by color. A limit
// of zero or below ends it.
void EnemyRipple_Start(ENEMY_RIPPLE *ripple, float limit, uint32_t color);

// Advances ripple by a frame and warps its grid around pos, a position in
// the play area.
void EnemyRipple_Update(ENEMY_RIPPLE *ripple, VEC3 pos);

// Ends ripple and frees its grid.
void EnemyRipple_Destroy(ENEMY_RIPPLE *ripple);
