#pragma once

#include "core/gfx.h"

// The interface between the frontend (frontend.c), which batches quads,
// keeps the last two ticks and blends them, and a backend, which owns the
// GPU objects. A backend draws in the order of the calls it receives.

typedef enum {
    GFX_PASS_SCREEN, // the logical screen of a tick
    GFX_PASS_WINDOW, // the window, at its own resolution
} GFX_PASS;

// Maps logical-screen pixels to the pixels of a pass's target, which is
// width x height: target = logical * scale + offset. rect is the part of
// the target that shows the logical screen; the rest is border.
typedef struct {
    int32_t width;
    int32_t height;
    float scale_x;
    float scale_y;
    float offset_x;
    float offset_y;
    GFX_RECT rect;
    GFX_COLOR border;
    GFX_FILTER filter;
} GFX_PASS_OUTPUT;

// Holds a view as a backend draws it. projection includes the viewport, so
// that view and then projection map a position to logical-screen pixels in
// x and y, and to depth from 0 to 1 in z. scissor is the viewport in
// logical-screen pixels.
typedef struct {
    MAT4 view;
    MAT4 projection;
    GFX_FOG fog;
    float scissor_x;
    float scissor_y;
    float scissor_width;
    float scissor_height;
} GFX_PASS_VIEW;

// Holds consecutive quads that share a state, a texture and a view.
// first and count are in vertices, 4 per quad.
typedef struct {
    GFX_STATE state;
    GFX_TEXTURE *texture;
    int32_t view;
    int32_t first;
    int32_t count;
} GFX_BATCH;

struct GFX_TEXTURE {
    int32_t width;
    int32_t height;
    bool indexed;
    void *handle; // the backend's, nullptr without a backend
    // Links the live textures, or the freed ones that wait for the next
    // tick, because the last tick may still draw them.
    GFX_TEXTURE *next;
};

typedef struct {
    RESULT (*init)(SDL_Window *window, int32_t width, int32_t height);
    void (*shutdown)(void);
    // Creates a texture from top-down RGBA pixels, or with undefined
    // contents when pixels is nullptr.
    RESULT (*create_texture)(
        int32_t width, int32_t height, const uint8_t *pixels, void **out);
    RESULT (*create_indexed)(int32_t width, int32_t height, void **out);
    void (*upload_indices)(void *handle, GFX_RECT rect, const uint8_t *indices);
    void (*upload_palette)(
        void *handle, int32_t first, int32_t count, const GFX_COLOR *colors);
    void (*upload_texture)(void *handle, GFX_RECT rect, const IMAGE *image);
    void (*free_texture)(void *handle);
    // Starts drawing into the target of pass. Clears the border to
    // output->border and output->rect to clear, with depth 1. With preserve,
    // keeps the previous screen's color as the background instead.
    void (*begin_pass)(
        GFX_PASS pass, GFX_COLOR clear, const GFX_PASS_OUTPUT *output,
        bool preserve);
    // Draws batches, whose vertices are in vertices and whose views are in
    // views.
    void (*draw)(
        const GFX_PASS_VIEW *views, const GFX_BATCH *batches,
        int32_t batch_count, const GFX_VERTEX *vertices);
    // Clears the view's viewport, its scissor rect: the color with
    // GFX_CLEAR_COLOR, the depth to 1 with GFX_CLEAR_DEPTH.
    void (*clear)(uint32_t flags, GFX_COLOR color, const GFX_PASS_VIEW *view);
    // Finishes the pass. A window pass is then shown in the window.
    void (*end_pass)(void);
    // Shows the logical screen of the last screen pass in the window,
    // scaled into output->rect.
    void (*blit_screen)(const GFX_PASS_OUTPUT *output);
    // Reads the target of the open pass of the given kind, or else of the
    // last one.
    RESULT (*read_pixels)(
        GFX_PASS pass, const ALLOCATOR *allocator, IMAGE *out);
    // Sets Gfx_SetScreen16Bit's depth between passes, clearing the screen.
    // nullptr accepts it.
    RESULT (*set_screen_16bit)(bool on);
} GFX_BACKEND;

extern const GFX_BACKEND g_GfxBackendNull;

// Starts the frontend on backend with a logical screen of width x height,
// after backend->init succeeds. Gfx_Init calls it with the platform's
// backend; tests call it with their own.
RESULT GfxFrontend_Start(
    const GFX_BACKEND *backend, SDL_Window *window, int32_t width,
    int32_t height);

// Releases the textures waiting to be freed and stops the backend.
void GfxFrontend_Stop(void);

// Returns the id of quad index of the tick drawn last, or of the tick being
// drawn, for tests.
uint64_t GfxFrontend_GetQuadId(int32_t index);

// Returns the pass output that fits a width x height logical screen into
// output.
GFX_PASS_OUTPUT GfxOutput_Fit(
    const GFX_OUTPUT *output, int32_t width, int32_t height);
