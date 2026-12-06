#pragma once

#include "th06/anm.h"

#include "core/math/mat4.h"

// Holds the play area, the area the player moves in, the viewport that
// gameplay draws through and the camera over it. ScreenEffect_Shake
// moves the play area, and gameplay reads it moved.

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
    struct {
        VEC3 offset; // x and y shift the view, z scales the distance
        MAT4 view;
        MAT4 projection;
        GFX_FOG fog;
    } camera;
} PLAYFIELD;

extern const PLAYFIELD *const g_Playfield;

// Zeroes everything but the fog, then sets the area to 32, 16, 384 x 448
// and the player area to 8, 16, 368 x 416.
void Playfield_Reset(void);

// Sets the area back to 32, 16, 384 x 448.
void Playfield_ResetArea(void);

// Moves the area.
void Playfield_SetArea(PLAY_RECT area);

// Sets the viewport from the area, with depth 0.5 to 1, and the camera
// matrices from the viewport and the camera offset.
void Playfield_Update(void);

// Sets the viewport to the whole screen or to the area, keeping its depth.
void Playfield_SetViewport(bool whole_screen);

// Sets the camera offset that Playfield_Update applies.
void Playfield_SetCameraOffset(VEC3 offset);

// Sets the viewport depth to 0 to 0.5 and the camera matrices without the
// offset.
void Playfield_SetFixedCamera(void);

// Sets the fog that Playfield_GetDraw draws with.
void Playfield_SetFog(GFX_FOG fog);

// Returns whether a box centered at x, y lies at least partly inside the
// area.
bool Playfield_IsInArea(float x, float y, float width, float height);

// Returns a draw through the camera and its fog.
ANM_DRAW Playfield_GetDraw(void);

// Returns a draw in screen coordinates, clipped and depth-mapped by the
// viewport.
ANM_DRAW Playfield_GetScreenDraw(void);
