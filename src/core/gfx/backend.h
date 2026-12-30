#pragma once

#include "core/gfx.h"

// Declares the interface between core/gfx, which batches quads and blends
// the last two ticks, and a backend, which owns the GPU objects and draws
// in the order of its calls.

typedef enum {
    GFX_PASS_SCREEN, // the logical screen of a tick
    GFX_PASS_WINDOW, // the window, at its own resolution
} GFX_PASS;

// Maps logical-screen pixels to the pixels of a pass's target:
// target = logical * scale + offset.
typedef struct {
    // The target's size.
    int32_t width;
    int32_t height;

    // The scale from logical-screen pixels to target pixels.
    float scale_x;
    float scale_y;

    // The offset from logical-screen pixels to target pixels.
    float offset_x;
    float offset_y;

    // The part of the target that shows the logical screen.
    GFX_RECT rect;

    // The color of the rest of the target.
    GFX_COLOR border;
    GFX_FILTER filter;
} GFX_PASS_OUTPUT;

// Holds a view as a backend draws it.
typedef struct {
    MAT4 view;

    // The projection, viewport and offset included, so that view and then
    // projection map a position to logical-screen pixels and depth.
    MAT4 projection;

    // view times the view's own projection, without the viewport, as DXVK
    // multiplies its world-view-projection matrix.
    MAT4 view_projection;
    GFX_FOG fog;

    // As in GFX_VIEW.
    bool pretransformed;

    // As in GFX_VIEW.
    float offset_x;

    // As in GFX_VIEW.
    float offset_y;
    float min_z;
    float max_z;

    // The viewport in logical-screen pixels.
    float scissor_x;
    float scissor_y;
    float scissor_width;
    float scissor_height;
} GFX_PASS_VIEW;

// Holds what the screen pass draws a quad with a world by, as DXVK's
// fixed-function path does.
typedef struct {
    // World times view times projection.
    MAT4 world_view_projection;

    // The z column of world times view, which gives fog its depth.
    VEC4 world_view_z;
} GFX_PASS_OBJECT;

// Holds the objects of the screen pass's quads.
typedef struct {
    // For each vertex, the number of its quad's record, or 0 for none.
    const uint32_t *numbers;

    // The records of the tick so far, from number 1. Record 0 is unused.
    const GFX_PASS_OBJECT *records;
    int32_t count;
} GFX_PASS_OBJECTS;

// Bounds the records of one tick, record 0 included: a quad with a world
// past it is drawn with its world applied on the CPU.
#define GFX_PASS_OBJECT_LIMIT (204 * 2048)

// Holds consecutive quads that share a state, a texture and a view.
typedef struct {
    GFX_STATE state;
    GFX_TEXTURE *texture;
    int32_t view;

    // The first vertex, 4 per quad.
    int32_t first;

    // The number of vertices.
    int32_t count;
} GFX_BATCH;

// Holds a quad as it was drawn.
typedef struct {
    GFX_VERTEX vertices[4];
    GFX_VIEW view;
    bool has_world;

    // The quad's world, or the identity when has_world is false.
    MAT4 world;
} GFX_QUAD_DRAW;

struct GFX_BACKEND {
    RESULT (*init)(SDL_Window *window, int32_t width, int32_t height);
    void (*shutdown)(void);

    // Creates a texture from top-down RGBA pixels, or with undefined
    // contents when pixels is nullptr.
    RESULT (*create_texture)(
        int32_t width, int32_t height, const uint8_t *pixels, void **out);
    RESULT (*create_target)(
        int32_t width, int32_t height, GFX_TARGET_FORMAT format, void **out);
    void (*set_target)(void *handle);
    RESULT (*read_target)(void *handle, const ALLOCATOR *allocator, IMAGE *out);
    RESULT (*create_indexed)(int32_t width, int32_t height, void **out);
    void (*upload_indices)(void *handle, GFX_RECT rect, const uint8_t *indices);
    void (*upload_palette)(
        void *handle, int32_t first, int32_t count, const GFX_COLOR *colors);
    void (*upload_texture)(void *handle, GFX_RECT rect, const IMAGE *image);
    void (*free_texture)(void *handle);

    // Starts drawing into the target of pass. Clears the border to
    // output->border and output->rect to clear, with depth 1. keep keeps
    // the previous screen's color, and with it its depth, instead.
    void (*begin_pass)(
        GFX_PASS pass, GFX_COLOR clear, const GFX_PASS_OUTPUT *output,
        GFX_KEEP keep);

    // Draws batches, whose vertices are in vertices and whose views are in
    // views. objects is nullptr in the window pass, and in a screen pass of
    // a backend that does not take objects.
    void (*draw)(
        const GFX_PASS_VIEW *views, const GFX_BATCH *batches,
        int32_t batch_count, const GFX_VERTEX *vertices,
        const GFX_PASS_OBJECTS *objects);

    // Clears the view's scissor rect: the color with GFX_CLEAR_COLOR, the
    // depth to 1 with GFX_CLEAR_DEPTH.
    void (*clear)(uint32_t flags, GFX_COLOR color, const GFX_PASS_VIEW *view);

    // Finishes the pass. A window pass is then shown in the window.
    void (*end_pass)(void);

    // Shows the logical screen of the last screen pass in the window,
    // scaled into output->rect.
    void (*blit_screen)(const GFX_PASS_OUTPUT *output);

    // Reads the target of the open pass of the given kind, or else of the
    // last one, into out, reusing out's pixels when the size matches.
    // Leaves out empty on failure.
    RESULT (*read_pixels)(
        GFX_PASS pass, const ALLOCATOR *allocator, IMAGE *out);

    // Sets Gfx_SetScreen16Bit's depth between passes, clearing the screen.
    // nullptr accepts it.
    RESULT (*set_screen_16bit)(bool on);

    // Returns whether the screen pass projects quads with a world through
    // their records. nullptr returns false: their vertices come with the
    // world applied.
    bool (*takes_objects)(void);
};

extern const GFX_BACKEND g_GfxBackendNull;

// Starts the renderer as Gfx_Init does, on backend, after backend->init
// succeeds. Gfx_Shutdown stops it.
RESULT Gfx_InitBackend(
    const GFX_BACKEND *backend, SDL_Window *window, int32_t width,
    int32_t height);

// Returns the handle the backend created texture with, or nullptr.
void *GfxTexture_GetHandle(const GFX_TEXTURE *texture);

// Returns the id of quad index of the tick drawn last, or of the tick being
// drawn.
uint64_t Gfx_GetQuadId(int32_t index);

// Return the quads of the tick drawn last, or of the tick being drawn,
// and one of them.
int32_t Gfx_GetQuadCount(void);
GFX_QUAD_DRAW Gfx_GetQuadDraw(int32_t index);

// Returns the pass object of a quad with world in view, multiplied in
// DXVK's float order.
GFX_PASS_OBJECT GfxObject_Project(const MAT4 *world, const GFX_VIEW *view);

// Returns the pass output that fits a width x height logical screen into
// output.
GFX_PASS_OUTPUT GfxOutput_Fit(
    const GFX_OUTPUT *output, int32_t width, int32_t height);

// Records uploads in draw order and applies them to the logical texture.
void Gfx_UploadTexture(GFX_TEXTURE *texture, GFX_RECT rect, const IMAGE *image);
void Gfx_UploadIndices(
    GFX_TEXTURE *texture, GFX_RECT rect, const uint8_t *indices);
void Gfx_UploadPalette(
    GFX_TEXTURE *texture, int32_t first, int32_t count,
    const GFX_COLOR *colors);
