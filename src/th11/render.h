#pragma once

#include "th11/anm.h"

// Owns the three runtime cameras and the offscreen composition pipeline.
// Registers animation updates and the original draw-layer priorities.

typedef enum : int32_t {
    RENDER_STAGE_PLAY_AREA,
    RENDER_STAGE_SCREEN,
    RENDER_STAGE_BACKGROUND,
    RENDER_STAGE_COUNT,
} RENDER_STAGE;

typedef struct {
    VEC3 position;
    VEC3 direction;
    VEC3 up;
    VEC3 eye_offset;

    // Keeps the right vector last computed by perspective selection.
    VEC3 right;
    float fov;
    VIEWPORT viewport;
    VEC2 origin;
    float fog_near;
    float fog_far;
    uint32_t fog_color;

    // Keeps fractional channels in BGRA order before packing.
    float fog_channels[4];
} RENDER_CAMERA;

// Sets the startup cameras and resets drawing state.
void Render_Reset(void);

// Sets the full-screen camera defaults used by runtime scene changes.
void Render_ResetCameras(void);

// Returns the stored camera of stage.
const RENDER_CAMERA *Render_GetCamera(RENDER_STAGE stage);

// Replaces the stored camera of stage.
void Render_SetCamera(RENDER_STAGE stage, const RENDER_CAMERA *camera);

// Applies stage's viewport-centered flat projection.
void Render_Select(RENDER_STAGE stage);

// Applies stage's stored pose and perspective projection.
void Render_SelectPerspective(RENDER_STAGE stage);

// Replaces the active viewport, preserving camera templates and matrices.
void Render_SetViewport(VIEWPORT viewport);

// Enables distance fog for the active camera's world geometry.
void Render_SetFog(bool enabled);

// Sets the physical device fog independently of camera selection.
void Render_SetFogParameters(float near, float far, uint32_t color);

const GFX_VIEW *Render_GetWorldView(void);
const ANM_DRAW *Render_GetDraw(void);

// Moves screen geometry by shake until the frame resets the camera offsets.
void Render_SetShake(VEC2 shake);
VEC2 Render_GetShake(void);

void Render_SetClearColor(uint32_t color);

// Registers animation updates and the complete ordered drawing pipeline.
RESULT Render_Register(void);

// Binds text.anm's targets and starts their composite scripts once loaded.
void Render_PrepareTargets(void);

// Releases embedded composite VMs and the file-lifetime subscription.
void Render_Shutdown(void);

// Sets the tint consumed by the next overlay composite draw.
void Render_SetOverlayColor(uint32_t color);
