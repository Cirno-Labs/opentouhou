#pragma once

#include "th08/anm/vm.h"

#include "core/gfx.h"

// Drops pixels whose alpha is below this many 255ths, as the original's
// alpha test does.
#define ANM_ALPHA_REF 4

// Identifies th08's views, so that each blends with itself between ticks.
typedef enum {
    ANM_VIEW_SCREEN = 1,
    ANM_VIEW_PLAY_AREA, // clipped to the camera viewport
    ANM_VIEW_HUD, // clipped to the camera viewport made full
    ANM_VIEW_CAMERA, // the fixed gameplay camera
    ANM_VIEW_STAGE, // the background camera
    ANM_VIEW_STAGE_ALT, // the background camera after a wrap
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
} ANM_DRAW;

// Holds one vertex of a triangle strip, in screen pixels.
typedef struct {
    VEC3 pos;
    uint32_t color; // 0xAARRGGBB
    VEC2 uv;
} ANM_STRIP_VERTEX;

// Holds one vertex of a colored triangle fan or strip, in screen pixels.
typedef struct {
    VEC3 pos;
    uint32_t color; // 0xAARRGGBB
} ANM_FAN_VERTEX;

// Moves center, a sprite's projected position in screen pixels, before it
// is drawn there. May change vm.
typedef void (*ANM_PROJECT_CALLBACK)(ANM_VM *vm, VEC3 *center);

// Returns a draw on the screen view, with unconditional depth writes.
ANM_DRAW Anm_GetScreenDraw(void);

// Returns the screen view clipped to viewport, with positions in screen
// pixels.
GFX_VIEW Anm_GetScreenView(VIEWPORT viewport, uint32_t id);

// Fills rect with color (0xAARRGGBB), alpha blended, without depth.
void Anm_DrawRect(GFX_RECT rect, uint32_t color);

// Fills the screen box from min to max as Anm_DrawRect does, with edges
// between pixels.
void Anm_DrawBox(VEC2 min, VEC2 max, uint32_t color);

// Sets the views of both cameras and right, the stage camera's right
// vector.
void Anm_SetCameras(const GFX_VIEW *fixed, const GFX_VIEW *stage, VEC3 right);

// Makes camera the one that projected and 3D sprites go through. Setting up
// the stage camera also takes its right vector, which sizes projected
// sprites from then on, through either camera.
void Anm_SetCamera(ANM_CAMERA camera);

// Records camera, or -1 for none, as the one the last 3D sprite set up. A
// 3D sprite sets up its camera only when it differs from this one.
void Anm_SetLastCamera(int32_t camera);

// Scales each channel of the colors sprites are drawn in by the channel
// of color, 0x80 for 1, up to 0xff.
void Anm_SetColorModulation(uint32_t color);

void Anm_ResetColorModulation(void);

// Moves every sprite drawn by x and y screen pixels.
void Anm_SetShake(float x, float y);

// Returns the offset that Anm_SetShake set.
VEC2 Anm_GetShake(void);

// Draws a sprite rotated about its position, as Anm_DrawUnrotated without z
// rotation. Skips hidden sprites and those outside the viewport.
void Anm_Draw(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws as Anm_Draw, without pixel rounding when unrotated.
void Anm_DrawRotatedNoRound(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws with the draw that vm's draw_mode picks.
void Anm_DrawSprite(ANM_VM *vm, const ANM_DRAW *draw);

// Draws an axis-aligned sprite with rounded screen edges.
void Anm_DrawUnrotated(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws an axis-aligned sprite without pixel rounding.
void Anm_DrawNoRound(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws a sprite at its 3D position projected through the current camera.
// Skips it when its projected depth is outside 0 to 1.
void Anm_DrawProjected(const ANM_VM *vm, const ANM_DRAW *draw);

// Draws as Anm_DrawProjected, after callback has moved the projected
// position.
void Anm_DrawProjectedWithCallback(
    ANM_VM *vm, const ANM_DRAW *draw, ANM_PROJECT_CALLBACK callback);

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

// Draws count vertices as an untextured triangle fan with the blend of vm,
// without depth writes.
void Anm_DrawColoredFan(
    const ANM_VM *vm, const ANM_FAN_VERTEX *vertices, int32_t count,
    const ANM_DRAW *draw);

// Draws count vertices as an untextured triangle strip with the blend the
// last draw left, depth writes as draw says.
void Anm_DrawColoredStrip(
    const ANM_FAN_VERTEX *vertices, int32_t count, const ANM_DRAW *draw);
