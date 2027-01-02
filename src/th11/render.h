#pragma once

#include "th11/anm.h"

// Holds the three render stages, each a camera with a viewport, and adds
// the elements that draw each frame: the ANM layers and the passes that
// compose text.anm's render targets onto the screen.

typedef enum : int32_t {
    RENDER_STAGE_PLAY_AREA,
    RENDER_STAGE_SCREEN,
    RENDER_STAGE_BACKGROUND,
    RENDER_STAGE_COUNT,
} RENDER_STAGE;

// The camera of a render stage, as the stage background moves it.
typedef struct {
    VEC3 position;
    VEC3 direction; // where it looks, from position
    VEC3 up;
    VEC3 eye_offset; // moves the eye, not the point it looks at
    // Holds how far the stage script moved the camera this update.
    VEC3 scroll_step;
    // Holds the right vector that Render_SelectPerspective computed last.
    VEC3 right;
    float fov; // radians, vertical
    VIEWPORT viewport;
    // Moves every sprite drawn without the camera's matrices, in pixels.
    VEC2 origin;
    // Holds the view depths over which sprites fade to fog_color.
    float fog_near;
    float fog_far;
    uint32_t fog_color; // 0xAARRGGBB
    // Holds the fog color's channels as floats, blue first.
    float fog_channels[4];
} RENDER_CAMERA;

// Sets the cameras to their start-up values and resets the drawing state.
void Render_Reset(void);

// Sets every camera to the full screen, looking down from z 1000, and the
// screen's camera to the origin. Also hands ANM the background camera as
// the stage camera, until a stage publishes its own.
void Render_ResetCameras(void);

const RENDER_CAMERA *Render_GetCamera(RENDER_STAGE stage);
void Render_SetCamera(RENDER_STAGE stage, const RENDER_CAMERA *camera);

// Makes stage the one that ANM draws through, with a flat projection
// centered on its viewport.
void Render_Select(RENDER_STAGE stage);

// Makes stage the one that ANM draws through, with its camera's position
// and perspective.
void Render_SelectPerspective(RENDER_STAGE stage);

// Replaces the viewport of the selected stage until the next selection.
// Leaves the cameras unchanged.
void Render_SetViewport(VIEWPORT viewport);

// Switches the device's distance fog for world geometry.
void Render_SetFog(bool enabled);

// Sets the device's fog depths and color (0xAARRGGBB). The cameras keep
// their own.
void Render_SetFogParameters(float near, float far, uint32_t color);

// Returns the view of the selected stage that quads drawn in 3D go
// through: its camera's matrices and its viewport.
const GFX_VIEW *Render_GetWorldView(void);

// Returns the draw of the selected stage, for sprites in screen pixels.
const ANM_DRAW *Render_GetDraw(void);

// Sets the offset of the screen shake, which the start of each frame's
// drawing and the layer at draw priority 40 set back to zero.
void Render_SetShake(VEC2 shake);
VEC2 Render_GetShake(void);

// Sets the color (0xAARRGGBB) that each frame starts from.
void Render_SetClearColor(uint32_t color);

// Adds the elements: the start of each frame's drawing (draw priority 1),
// the ANM updates (calc 8 for the secondary list, 26 for the primary one),
// a draw element for each ANM layer and each composite pass, and the end
// of the frame (draw 68).
RESULT Render_Register(void);

// Binds text.anm's render targets and starts their composite scripts,
// once text.anm is loaded.
void Render_PrepareTargets(void);

// Frees the render targets and their composite sprites.
void Render_Shutdown(void);

// Sends interrupt to the primary composite's script, which takes it at
// its next Render_StepPrimary. Nothing else runs that script.
void Render_InterruptPrimary(int16_t interrupt);

// Runs the primary composite's script for one frame.
void Render_StepPrimary(void);

// Sets the tint of the next overlay composite pass (0xAARRGGBB).
void Render_SetOverlayColor(uint32_t color);

// Sets the overlay's tint back to white, as drawing the overlay does.
void Render_ClearOverlayColor(void);

// Returns the tint of the next overlay composite pass.
uint32_t Render_GetOverlayColor(void);
