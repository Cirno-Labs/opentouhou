#pragma once

// Holds the two render stages, the play area and the screen, each a camera
// with a viewport, and adds the elements that start each frame's drawing
// and that update and draw the ANM layers.

#include "th095/anm.h"

#include "core/base/result.h"
#include "core/math/mat4.h"
#include "core/math/vec.h"

#include <stdint.h>

typedef enum : int32_t {
    RENDER_STAGE_PLAY_AREA,
    RENDER_STAGE_SCREEN,
    RENDER_STAGE_COUNT,
} RENDER_STAGE;

// The camera of a render stage, as the stage background moves it.
typedef struct {
    VEC3 position;
    VEC3 direction; // where it looks, from position
    VEC3 up;
    VEC3 eye_offset; // moves the eye, not the point it looks at
    float fov; // radians, vertical
    VIEWPORT viewport;
    // Moves every sprite drawn without the camera's matrices, in pixels,
    // from the next selection of the stage on.
    VEC2 origin;
    // The fog of the quads drawn through the camera while Render_SetFog
    // enables it: view depths and a color (0xAARRGGBB, its alpha unused).
    float fog_near;
    float fog_far;
    uint32_t fog_color;
} RENDER_CAMERA;

// Sets both cameras to their start-up values and the clear color to black.
void Render_Reset(void);

// Returns the camera of stage, for the stage background to move.
RENDER_CAMERA *Render_GetCamera(RENDER_STAGE stage);

// Makes stage the one that ANM draws through, with its camera's matrices
// and viewport.
void Render_Select(RENDER_STAGE stage);

// Like Render_Select, with the flat camera that looks straight at the
// viewport's pixels instead of the stage's own. Projected sprites keep the
// size of the camera selected last with Render_Select.
void Render_SelectFlat(RENDER_STAGE stage);

// Switches the fog of the quads drawn through the camera, as the device's
// fog switch, and selects the stage selected last again to apply it.
void Render_SetFog(bool enabled);

// Returns the view of the stage selected last that quads drawn in 3D go
// through: its camera's matrices and its viewport.
const GFX_VIEW *Render_GetWorldView(void);

// Returns the draw of the stage selected last, for sprites in screen
// pixels.
const ANM_DRAW *Render_GetDraw(void);

// Sets the color (0xAARRGGBB) that each frame starts from; 0 keeps the
// last frame's pixels.
void Render_SetClearColor(uint32_t color);

// Returns the color that Render_SetClearColor set last.
uint32_t Render_GetClearColor(void);

// Ready a tick: the first selects the flat screen before the updates, the
// second switches the fog off before the draws.
void Render_BeginCalc(void);
void Render_BeginDraw(void);

// Adds the elements: the start of each frame's drawing (draw priority 0),
// the ANM update (calc 9) and a draw element for each ANM layer.
RESULT Render_Register(void);
