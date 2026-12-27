#pragma once

#include "th095/anm/vm.h"

#include "core/gfx.h"

// The alpha test drops pixels whose alpha is below this many 255ths.
#define ANM_ALPHA_REF 4

// Identifies th095's views.
typedef enum {
    ANM_VIEW_SCREEN = 1,
    ANM_VIEW_PLAY_AREA, // the play area camera's viewport
    ANM_VIEW_WORLD, // the active camera, for quads drawn in 3D
} ANM_VIEW;

typedef struct {
    GFX_VIEW view;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;
} ANM_DRAW;

// Holds the camera of the render stage that the game selected last
// (render.h).
typedef struct {
    GFX_VIEW view; // view, projection and the stage's viewport
    VEC3 right; // its length, projected, sizes projected sprites
    // Moves every sprite drawn without the camera's matrices, in screen
    // pixels: the stage's screen shake.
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
// alpha unused) at far, by the distance from eye, the play area camera's
// position.
void Anm_SetDistanceFade(float near, float far, uint32_t color);
void Anm_SetFadeEye(VEC3 eye);

// Scales each channel of the colors sprites are drawn in by the channel
// of color, 0x80 for 1, up to 0xff.
void Anm_SetColorModulation(uint32_t color);

void Anm_ResetColorModulation(void);

// Sets the blend back to alpha and forgets the texture coordinates of
// ANM_DRAW_MODE_WORLD, which draws keep from the VM drawn before, as the
// original's device reset does. The next VM sets its blend unless its
// mode is ANM_BLEND_KEEP.
void Anm_ResetDrawState(void);

// Fills rect of the screen with color (0xAARRGGBB), untextured, and
// resets the draw state as Anm_ResetDrawState does.
void Anm_DrawRect(GFX_RECT rect, uint32_t color);

// Draws vm with the draw that its draw_mode picks, if shown and visible
// with a nonzero alpha in color.
void Anm_DrawSprite(ANM_VM *vm, const ANM_DRAW *draw);

// Runs Anm_DrawSprite for every VM of layer that is not being removed, in
// the order the last update listed them.
void Anm_DrawLayer(int32_t layer, const ANM_DRAW *draw);
