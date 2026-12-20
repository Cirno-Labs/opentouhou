#pragma once

#include "th09/anm.h"
#include "th09/side.h"

#include "core/math/vec.h"

// Holds the play area, the area the players move in and the viewports that
// each side draws through. Play-area x is 0 at the middle of a side.

// A rectangle in play-area pixels.
typedef struct {
    float x;
    float y;
    float width;
    float height;
} PLAY_RECT;

typedef struct {
    PLAY_RECT area;
    PLAY_RECT player_area; // where a player may move
    // The screen rectangles of the two play areas, and the whole screen for
    // SIDE_SHARED.
    VIEWPORT viewports[SIDE_COUNT];
    // The offsets in pixels that each view's sprites shake by.
    VEC2 shakes[SIDE_COUNT];
    // The view whose play area the sent effects and extra attacks start
    // in. Each frame starts on SIDE_SHARED; each side's update moves it to
    // that side, and some sends and attacks move it on.
    SIDE_ID camera;
} PLAYFIELD;

extern const PLAYFIELD *const g_Playfield;

// Sets the area to -144, 0, 288 x 448, the player area to -136, 16,
// 272 x 416 and the viewports to 16, 16 and 336, 16, both 288 x 448.
// Clears the shakes and makes SIDE_SHARED the camera.
void Playfield_Reset(void);

// Makes side's view the camera.
void Playfield_SetCamera(SIDE_ID side);

// Sets the offset that the sprites of side's view shake by, in the draws
// that Playfield_GetDraw returns from then on.
void Playfield_SetShake(SIDE_ID side, VEC2 shake);

// Returns whether a box centered at x, y lies at least partly inside the
// area. The original ignores the size of the area.
bool Playfield_IsInArea(float x, float y, float width, float height);

// Returns the screen position of pos in the play area of side.
VEC3 Playfield_ToScreen(SIDE_ID side, VEC3 pos);

// Returns the position in the play area of side of the screen position pos.
VEC3 Playfield_FromScreen(SIDE_ID side, VEC3 pos);

// Returns a draw on the view of side clipped to its viewport, blended
// between ticks, that shakes by side's shake as it stands now.
ANM_DRAW Playfield_GetDraw(SIDE_ID side);
