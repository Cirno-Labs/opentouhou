#pragma once

#include "th09/anm/vm.h"
#include "th09/side.h"

#include "core/gfx.h"

// Drops pixels whose alpha is below this many 255ths, as the original's
// alpha test does.
#define ANM_ALPHA_REF 4

// Identifies th09's views, so that each blends with itself between ticks.
// A view of one side is the first view of its kind plus the SIDE_ID.
typedef enum {
    ANM_VIEW_SCREEN = 1,
    ANM_VIEW_PLAY_AREA, // clipped to the side's camera viewport
    ANM_VIEW_CAMERA = ANM_VIEW_PLAY_AREA + SIDE_COUNT, // the fixed camera
    ANM_VIEW_STAGE = ANM_VIEW_CAMERA + SIDE_COUNT, // the background camera
} ANM_VIEW;

typedef enum {
    ANM_CAMERA_FIXED,
    ANM_CAMERA_STAGE,
    ANM_CAMERA_COUNT,
} ANM_CAMERA;

typedef struct {
    GFX_VIEW view;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;
    // Blends between ticks, matched by presentation generation and part.
    bool interpolate;
    // Distinguishes repeated draws of one VM within a tick. Quad n of a
    // strip or fan takes part + n.
    uint32_t part;
    // Moves each quad by x and y: screen pixels, or world units for a 3D
    // sprite.
    VEC2 shake;
} ANM_DRAW;

// Holds one vertex of a textured triangle strip or fan, in screen pixels.
typedef struct {
    VEC3 pos;
    uint32_t color; // 0xAARRGGBB
    VEC2 uv;
} ANM_STRIP_VERTEX;

// Holds one vertex of a colored triangle strip, fan or line strip, in
// screen pixels.
typedef struct {
    VEC3 pos;
    uint32_t color; // 0xAARRGGBB
} ANM_FAN_VERTEX;

// Returns a draw on the screen view, with unconditional depth writes.
ANM_DRAW Anm_GetScreenDraw(void);

// Returns the screen view clipped to viewport, with positions in screen
// pixels.
GFX_VIEW Anm_GetScreenView(VIEWPORT viewport, uint32_t id);

// Fills rect with color (0xAARRGGBB), alpha blended, without depth.
void Anm_DrawRect(GFX_RECT rect, uint32_t color);

// Sets the views of both cameras of side: SIDE_P1 and SIDE_P2 for the
// play areas, SIDE_SHARED for the whole screen. right, the camera's right
// vector, sizes the sprites projected through side.
void Anm_SetCameras(
    SIDE_ID side, const GFX_VIEW *fixed, const GFX_VIEW *stage, VEC3 right);

// Makes camera of side the one that projected and 3D sprites go through.
void Anm_SetCamera(SIDE_ID side, ANM_CAMERA camera);

// Records camera, or -1 for none, as the one the last 3D sprite set up. A
// 3D sprite sets up its camera only when it differs from this one.
void Anm_SetLastCamera(int32_t camera);

// Scales each channel of the colors sprites are drawn in by the channel
// of color, 0x80 for 1, up to 0xff.
void Anm_SetColorModulation(uint32_t color);

void Anm_ResetColorModulation(void);

// Draws a sprite rotated about its position, as Anm_DrawUnrotated without z
// rotation. Skips hidden sprites and those outside the viewport.
void Anm_Draw(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws as Anm_Draw, without pixel rounding when unrotated.
void Anm_DrawRotatedNoRound(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws with the draw that vm's draw_mode picks.
void Anm_DrawSprite(ANM_VM *vm, const ANM_DRAW *draw);

// Draws an axis-aligned sprite with rounded screen edges.
void Anm_DrawUnrotated(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws as Anm_DrawUnrotated, mirrored horizontally.
void Anm_DrawUnrotatedMirrored(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws an axis-aligned sprite without pixel rounding.
void Anm_DrawNoRound(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws a sprite at its 3D position projected through the current camera.
// Skips it when its projected depth is outside 0 to 1.
void Anm_DrawProjected(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws the VM's quad, scaled and rotated, projected through the current
// camera.
void Anm_DrawProjected3D(ANM_VM *vm, const ANM_DRAW *draw);

// Draws the VM's quad in 3D through the camera that stage_camera picks.
// Like Anm_DrawProjected3D, refreshes the VM's draw matrix after a scale or
// rotation change, so the VM is not const.
void Anm_Draw3D(ANM_VM *vm, const ANM_DRAW *draw);

// Draws count vertices as a triangle strip with the texture and blending
// of vm, positions in screen pixels, texture coordinates including vm's
// scroll; skips a hidden or transparent vm.
void Anm_DrawStrip(
    const ANM_VM *vm, const ANM_STRIP_VERTEX *vertices, int32_t count,
    const ANM_DRAW *draw);

// Draws count vertices as a triangle fan with the texture and blending of
// vm, without depth writes. Unlike Anm_DrawStrip, draws a hidden vm too.
void Anm_DrawFan(
    const ANM_VM *vm, const ANM_STRIP_VERTEX *vertices, int32_t count,
    const ANM_DRAW *draw);

// Draws count vertices as an untextured triangle strip with the blend of vm,
// without depth writes.
void Anm_DrawColoredStrip(
    const ANM_VM *vm, const ANM_FAN_VERTEX *vertices, int32_t count,
    const ANM_DRAW *draw);

// Draws count vertices as an untextured triangle fan with the blend of vm,
// without depth writes.
void Anm_DrawColoredFan(
    const ANM_VM *vm, const ANM_FAN_VERTEX *vertices, int32_t count,
    const ANM_DRAW *draw);

// Draws count vertices as an untextured line strip one pixel wide, with
// the alpha blend and without depth writes, and leaves the alpha blend as
// the current blend. Segment n blends as part n of vm, or not when vm is
// nullptr.
void Anm_DrawColoredLineStrip(
    const ANM_VM *vm, const ANM_FAN_VERTEX *vertices, int32_t count,
    const ANM_DRAW *draw);
