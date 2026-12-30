#pragma once

#include "core/gfx/backend.h"

// Starts core/gfx with a backend that records what it draws, so that tests
// can check the quads of a tick and how they blend between ticks.

// Holds a quad of the screen: its vertices in its view's space, and its
// world, the identity when has_world is false.
typedef struct {
    GFX_VERTEX vertices[4];
    GFX_STATE state;
    GFX_TEXTURE *texture;

    // Holds the backend target handle; nullptr names the backbuffer.
    void *target;
    GFX_PASS_VIEW view;
    bool has_world;
    MAT4 world;
} GFX_RECORDED_QUAD;

// Holds a clear of the screen: its GFX_CLEAR flags and its view.
typedef struct {
    uint32_t flags;
    GFX_PASS_VIEW view;
} GFX_RECORDED_CLEAR;

typedef enum {
    GFX_RECORDED_EVENT_BIND,
    GFX_RECORDED_EVENT_CLEAR,
    GFX_RECORDED_EVENT_DRAW,
} GFX_RECORDED_EVENT_KIND;

typedef struct {
    GFX_RECORDED_EVENT_KIND kind;
    void *target;
    int32_t first_quad;
    int32_t quad_count;
    uint32_t flags;
    GFX_COLOR color;
    GFX_PASS_VIEW view;
} GFX_RECORDED_EVENT;

// Return logical-pass target switches, clears and backend submissions in
// call order since the last Gfx_BeginTick.
int32_t GfxRecorder_EventCount(void);
const GFX_RECORDED_EVENT *GfxRecorder_Event(int32_t index);

// Starts core/gfx on a 640 x 480 logical screen with the recording backend.
void GfxRecorder_Start(void);
void GfxRecorder_Stop(void);

// Return the quads drawn to the screen since the last Gfx_BeginTick, and
// one of them.
int32_t GfxRecorder_QuadCount(void);
const GFX_RECORDED_QUAD *GfxRecorder_Quad(int32_t index);

// Returns the id that quad index was drawn with.
uint64_t GfxRecorder_QuadId(int32_t index);

// Returns the RGBA8 image that texture was created with, updated by each
// upload, or nullptr for a texture created empty. An indexed texture's
// image shows its indices through its palette, starting all zero.
const IMAGE *GfxRecorder_TextureImage(const GFX_TEXTURE *texture);

// Returns the pixels of GfxRecorder_TextureImage, or nullptr.
const uint8_t *GfxRecorder_TexturePixels(const GFX_TEXTURE *texture);

// Returns how many copies of the screen were made since GfxRecorder_Start.
int32_t GfxRecorder_CopyCount(void);

// Makes the screen read back as a copy of image, which is 640 x 480, until
// GfxRecorder_Stop. Before it, a read back fails.
void GfxRecorder_SetScreen(const IMAGE *image);

// Returns how many times the screen was read back since GfxRecorder_Start.
int32_t GfxRecorder_ReadCount(void);

// Return the clears of the screen since the last Gfx_BeginTick, and the
// last of them, nullptr when there is none.
int32_t GfxRecorder_ClearCount(void);
const GFX_RECORDED_CLEAR *GfxRecorder_LastClear(void);

// Returns whether the last screen pass kept the screen of the tick before
// instead of clearing it.
bool GfxRecorder_ScreenPreserved(void);

// Presents the last tick, blended toward the tick before by t, and returns
// the vertices of quad index as the window draws them.
const GFX_VERTEX *GfxRecorder_Blend(float t, int32_t index);

// Returns the view that presents quad index at the given blend fraction.
const GFX_PASS_VIEW *GfxRecorder_BlendView(float t, int32_t index);
