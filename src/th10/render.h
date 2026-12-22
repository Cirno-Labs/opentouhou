#pragma once

// Holds the two render stages, the play area and the screen, each a camera
// with a viewport, and adds the elements that start each frame's drawing
// and that update and draw the ANM layers.

#include "th10/anm.h"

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
    // Moves every sprite drawn without the camera's matrices, in pixels.
    VEC2 origin;
} RENDER_CAMERA;

// Sets both cameras to their start-up values and the clear color to black.
void Render_Reset(void);

// Returns the camera of stage, for the stage background to move.
RENDER_CAMERA *Render_GetCamera(RENDER_STAGE stage);

// Makes stage the one that ANM draws through, with its camera's matrices
// and viewport.
void Render_Select(RENDER_STAGE stage);

// Returns the draw of the stage selected last, for sprites in screen
// pixels.
const ANM_DRAW *Render_GetDraw(void);

// Sets the offset of the screen shake, which the end of each frame's
// drawing sets back to zero.
void Render_SetShake(VEC2 shake);
VEC2 Render_GetShake(void);

// Sets the color (0xAARRGGBB) that each frame starts from.
void Render_SetClearColor(uint32_t color);

// Adds the elements: the start of each frame's drawing (draw priority 1),
// the ANM updates (calc 8 for the secondary list, 26 for the primary one),
// a draw element for each ANM layer and the end of the frame (draw 0x32).
RESULT Render_Register(void);
