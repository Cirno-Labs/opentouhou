#pragma once

#include "th11/anm/vm.h"

#include "core/gfx.h"

// Draws animation VMs, boxes and rectangles through the active camera.

// Drops pixels whose alpha is below this many 255ths.
#define ANM_ALPHA_REF 1

// Identifies a view, so that draws in it blend between ticks.
typedef enum {
    ANM_VIEW_SCREEN = 1,
    ANM_VIEW_PLAY_AREA,
    ANM_VIEW_BACKGROUND,
    ANM_VIEW_WORLD = 8,
} ANM_VIEW;

// Holds how Anm_DrawSprite and Anm_DrawLayer draw.
typedef struct {
    GFX_VIEW view;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;
    // Blends the draw between ticks, matched by the VM's presentation
    // generation and part.
    bool interpolate;
    // Distinguishes repeated draws of one VM within a tick.
    uint32_t part;
} ANM_DRAW;

// Holds the active projection and camera offset for animation drawing.
typedef struct {
    GFX_VIEW view;

    // Sizes projected sprites by its projected length.
    VEC3 right;
    // Moves every sprite drawn without the camera's matrices, in screen
    // pixels.
    VEC2 origin;
    VEC3 position;
    VEC3 fog_position;
    float fog_start;

    // Holds the fog color, each channel from 0 to 1.
    VEC3 fog_color;
} ANM_CAMERA;

// Returns a draw on the screen view, with unconditional depth writes.
ANM_DRAW Anm_GetScreenDraw(void);

// Returns the screen view clipped to viewport, with positions in screen
// pixels.
GFX_VIEW Anm_GetScreenView(VIEWPORT viewport, uint32_t id);

// Fills rect with color (0xAARRGGBB), alpha blended, without depth, on the
// screen view.
void Anm_DrawRect(GFX_RECT rect, uint32_t color);

// Fills the box from min to max as Anm_DrawRect does, with its edges where
// they fall between pixels.
void Anm_DrawBox(VEC2 min, VEC2 max, uint32_t color);

// Fills the box from min to max, in screen pixels, through draw's viewport
// and depth state. Keeps the source blend and blends the destination by
// inverse alpha.
void Anm_DrawSolidBox(VEC2 min, VEC2 max, uint32_t color, const ANM_DRAW *draw);

// Makes camera the one that the projected draw modes go through, whose
// origin moves the others. Keeps a copy.
void Anm_SetCamera(const ANM_CAMERA *camera);

// Replaces the viewport and keeps the camera's projection. Anm_SetCamera
// restores the camera's viewport.
void Anm_SetViewport(VIEWPORT viewport);

// Sets the distance range of the faded draw modes and the color they fade
// to, as 0xAARRGGBB.
void Anm_SetDistanceFade(float near, float far, uint32_t color);

// Scales each channel of the colors sprites are drawn in by the channel
// of color, 0x80 for 1, up to 0xff.
void Anm_SetColorModulation(uint32_t color);

// Draws sprites in their own colors again.
void Anm_ResetColorModulation(void);

// Draws vm with the draw that its draw_mode picks.
void Anm_DrawSprite(ANM_VM *vm, const ANM_DRAW *draw);

// Runs each on_draw callback, then Anm_DrawSprite, for every VM of layer
// that is not being removed, in the order the last update listed them.
void Anm_DrawLayer(int32_t layer, const ANM_DRAW *draw);

// Resets the drawing state at the start of a frame.
void Anm_ResetDrawState(void);

// Draws the fan of vm's ring. Set it as vm's on_draw.
void Anm_DrawRing(ANM_VM *vm);

// Sets whether draws write depth, until the next call.
void Anm_SetDepthWrite(bool enabled);
