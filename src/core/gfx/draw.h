#pragma once

#include "core/base/result.h"
#include "core/gfx/types.h"

// Records the quads of each tick, draws them on the logical screen and
// presents them in the window, blended between ticks.

// What pairing could not do in the run so far.
typedef struct {
    // Views whose key two different views of one tick shared.
    int32_t unpaired_views;

    // The largest step of a paired camera's eye between two ticks.
    float largest_camera_step;

    // Paired quads with a world in both ticks, once per tick.
    int32_t paired_worlds;

    // Paired worlds that blend element by element because a row has zero
    // length.
    int32_t zero_scale_worlds;

    // Paired worlds that blend element by element because they are sheared
    // or not affine.
    int32_t sheared_worlds;

    // Paired worlds that blend element by element because their
    // determinants have opposite signs.
    int32_t flipped_worlds;
} GFX_PAIR_STATS;

// Returns the view of the logical screen in its own pixels: x right,
// y down, z from 0 to 1, pixel centers at half integers. Without
// Gfx_Init, returns identity matrices and an empty viewport.
GFX_VIEW GfxView_GetScreen(void);

// Returns view with its projected positions moved by x and y
// logical-screen pixels, without moving the viewport or its scissor.
GFX_VIEW GfxView_OffsetPixels(const GFX_VIEW *view, float x, float y);

// Starts drawing a tick on the logical screen, cleared to clear. The program
// calls Gfx_BeginTick and Gfx_EndTick around each tick of the game.
void Gfx_BeginTick(GFX_COLOR clear);

// Keeps what keep names of the previous screen behind each new tick,
// including its interpolated presentations; depth not kept starts at 1.
// GFX_KEEP_NOTHING by default; set before Gfx_BeginTick.
void Gfx_SetPersistentScreen(GFX_KEEP keep);

// Sets the view of the quads that follow. The first view of a tick is
// GfxView_GetScreen(). Does nothing outside a tick.
void Gfx_SetView(const GFX_VIEW *view);

// Binds a logical-screen-sized renderable texture, or the backbuffer for
// nullptr. Preserves color and shares depth in draw order. Does nothing
// outside a tick.
RESULT Gfx_SetTarget(GFX_TEXTURE *texture);

// Draws a quad, vertices in perimeter order, without a texture when texture
// is nullptr. id identifies the quad across ticks, for blending, and must
// be unique within one tick; 0 draws it without blending. A duplicate id
// is fatal in debug builds. Blending moves the vertex positions and colors.
void Gfx_DrawQuad(
    const GFX_STATE *state, GFX_TEXTURE *texture, const GFX_VERTEX vertices[4],
    uint64_t id);

// Draws a quad as Gfx_DrawQuad does, but blends the center, scale and
// rotation of motion instead of the vertex positions, so a rotating sprite
// keeps its shape.
void Gfx_DrawSprite(
    const GFX_STATE *state, GFX_TEXTURE *texture, const GFX_VERTEX vertices[4],
    const GFX_MOTION *motion, uint64_t id);

// Draws a quad as Gfx_DrawQuad does, moved by object's world matrix as
// Direct3D's D3DTS_WORLD moves it, and identified by object. Blending
// splits the world into scale, rotation and translation; a world that does
// not split so blends element by element.
void Gfx_DrawObject(
    const GFX_STATE *state, GFX_TEXTURE *texture, const GFX_VERTEX vertices[4],
    const GFX_OBJECT *object);

// Finishes the tick's drawing of the logical screen, and pairs each of its
// quads and views with the same one in the tick before, for Gfx_Present.
void Gfx_EndTick(void);

// Keeps every view of the tick being drawn from blending with the tick
// before, for a scene change or a stage start.
void Gfx_CutViews(void);

GFX_PAIR_STATS Gfx_GetPairStats(void);
void Gfx_ResetPairStats(void);

// Clears the viewport of the current view mid-tick, in draw order: the
// color to color with GFX_CLEAR_COLOR, the depth to 1 with GFX_CLEAR_DEPTH.
// Does nothing outside a tick.
void Gfx_Clear(uint32_t flags, GFX_COLOR color);

// Sets whether the logical screen holds 16-bit color (5-6-5 bits, no
// alpha), as a 16-bit back buffer does: each draw's blended result is
// rounded to it. Off by default. Changing it clears the screen.
RESULT Gfx_SetScreen16Bit(bool on);

// Returns whether the renderer is started.
bool Gfx_IsStarted(void);

// Shows the last tick in the window, letterboxed. With interpolate off,
// scales the logical screen. With it on, draws the last tick again at
// window resolution, blended toward the previous tick by t, from 0 to 1.
// A texture change made between draws inside one tick can show one tick
// early.
RESULT Gfx_Present(bool interpolate, float t, const GFX_OUTPUT *output);

// Starts drawing on backend for Gfx_InitBackend, with a logical screen of
// width x height. Stop frees what the last ticks held, for Gfx_Shutdown.
void Gfx_StartDraw(const GFX_BACKEND *backend, int32_t width, int32_t height);
void Gfx_StopDraw(void);

// Returns the backend that draws, or nullptr while the renderer is stopped.
const GFX_BACKEND *Gfx_GetBackend(void);

// Returns the size of the logical screen, 0 x 0 while stopped.
void Gfx_GetScreenSize(int32_t *width, int32_t *height);

// Hands the quads queued so far in the tick to the backend, before a
// texture changes or the screen is read back.
void Gfx_Flush(void);

// Takes a freed texture and its backend handle, and frees both when the
// next tick begins, because the last tick may still draw it.
void Gfx_RetireTexture(GFX_TEXTURE *texture, void *handle);
