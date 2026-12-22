#pragma once

#include "th10/anm/vm.h"

#include "core/gfx.h"

// Identifies th10's views, so that each blends with itself between ticks.
typedef enum {
    ANM_VIEW_SCREEN = 1,
    ANM_VIEW_PLAY_AREA, // the play area camera's viewport
    ANM_VIEW_WORLD, // the active camera, for quads drawn in 3D
} ANM_VIEW;

typedef struct {
    GFX_VIEW view;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;
    // Blends between ticks, matched by presentation generation and part.
    bool interpolate;
    // Distinguishes repeated draws of one VM within a tick. Quad n of a
    // strip takes part + n.
    uint32_t part;
} ANM_DRAW;

// Holds the camera of one of the original's two render stages, the whole
// screen and the play area, as the game set it up last.
typedef struct {
    GFX_VIEW view; // view, projection and the stage's viewport
    VEC3 position; // where the distance fade measures from
    VEC3 right; // its length, projected, sizes projected sprites
    // Moves every sprite drawn without the camera's matrices, in screen
    // pixels.
    VEC2 origin;
} ANM_CAMERA;

// Returns a draw on the screen view, with unconditional depth writes.
ANM_DRAW Anm_GetScreenDraw(void);

// Returns the screen view clipped to viewport, with positions in screen
// pixels.
GFX_VIEW Anm_GetScreenView(VIEWPORT viewport, uint32_t id);

// Makes camera the one that the projected draw modes go through, whose
// origin moves the others. Keeps a copy.
void Anm_SetCamera(const ANM_CAMERA *camera);

// Fades the faded draw modes from no fade at near to color (0xAARRGGBB, its
// alpha unused) at far, by the distance from the camera's position.
void Anm_SetDistanceFade(float near, float far, uint32_t color);

// Scales each channel of the colors sprites are drawn in by the channel
// of color, 0x80 for 1, up to 0xff.
void Anm_SetColorModulation(uint32_t color);

void Anm_ResetColorModulation(void);

// Draws vm with the draw that its draw_mode picks. Skips a hidden or
// transparent vm and, but for the strip and the world quad, one outside
// draw's viewport. The ring draws through its on_draw callback, so its mode
// draws nothing here. Refreshes vm's draw matrix after a scale or rotation
// change, so vm is not const.
void Anm_DrawSprite(ANM_VM *vm, const ANM_DRAW *draw);

// Runs each on_draw callback, then Anm_DrawSprite, for every VM of layer
// that is not being removed, in the order the last update listed them.
void Anm_DrawLayer(int32_t layer, const ANM_DRAW *draw);
