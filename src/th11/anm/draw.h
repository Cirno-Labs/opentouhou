#pragma once

#include "th11/anm/vm.h"

#include "core/gfx.h"

// Submits animation geometry and owns camera-dependent draw state.
// Applies sprite colors and tracks presentation identities between ticks.

// Drops pixels whose alpha is below this many 255ths, as the original's
// alpha test does.
#define ANM_ALPHA_REF 1

// Identifies the default screen view across ticks.
typedef enum {
    ANM_VIEW_SCREEN = 1,
    ANM_VIEW_PLAY_AREA,
    ANM_VIEW_BACKGROUND,
    ANM_VIEW_WORLD = 8,
} ANM_VIEW;

typedef struct {
    GFX_VIEW view;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;
    // Blends between ticks, matched by presentation generation and part.
    bool interpolate;
    // Distinguishes repeated draws of one VM within a tick.
    uint32_t part;
} ANM_DRAW;

// Holds the active projection and camera offset for animation drawing.
typedef struct {
    GFX_VIEW view;

    // Sizes projected sprites through its projected length.
    VEC3 right;
    // Moves every sprite drawn without the camera's matrices, in screen
    // pixels.
    VEC2 origin;
    VEC3 position;
    VEC3 fog_position;
    float fog_start;

    // Keeps the primary camera's fractional RGB fog channels.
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

// Fills the box from min to max as Anm_DrawRect does, its edges where
// they fall between pixels, as the original's gauges.
void Anm_DrawBox(VEC2 min, VEC2 max, uint32_t color);

// Fills a pretransformed box through draw's viewport and depth state.
// Keeps the active source blend and sets inverse-alpha destination blending.
void Anm_DrawSolidBox(VEC2 min, VEC2 max, uint32_t color, const ANM_DRAW *draw);

// Makes camera the one that the projected draw modes go through, whose
// origin moves the others. Keeps a copy.
void Anm_SetCamera(const ANM_CAMERA *camera);

// Replaces the physical viewport without changing CPU camera projection.
// Anm_SetCamera restores the camera's physical viewport.
void Anm_SetViewport(VIEWPORT viewport);

// Sets the active camera's fog interval and packed clamp color.
void Anm_SetDistanceFade(float near, float far, uint32_t color);

// Scales each channel of the colors sprites are drawn in by the channel
// of color, 0x80 for 1, up to 0xff.
void Anm_SetColorModulation(uint32_t color);

void Anm_ResetColorModulation(void);

// Draws vm with the draw that its draw_mode picks.
void Anm_DrawSprite(ANM_VM *vm, const ANM_DRAW *draw);

// Runs each on_draw callback, then Anm_DrawSprite, for every VM of layer
// that is not being removed, in the order the last update listed them.
void Anm_DrawLayer(int32_t layer, const ANM_DRAW *draw);

// Resets the cached drawing state at the beginning of a frame.
void Anm_ResetDrawState(void);

// Draws a ring's fan from its layer callback.
void Anm_DrawRing(ANM_VM *vm);

// Sets the persistent depth-write state, including after fan drawing.
void Anm_SetDepthWrite(bool enabled);
