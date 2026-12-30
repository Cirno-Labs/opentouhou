#pragma once

#include "core/base/types.h"
#include "core/math/mat4.h"

// Declares the renderer's shared types: the opaque texture handle, colors,
// rectangles, draw states and views.

typedef struct GFX_TEXTURE GFX_TEXTURE;
typedef struct GFX_BACKEND GFX_BACKEND;

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
} GFX_COLOR;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} GFX_RECT;

typedef struct {
    // The position, in the space of the view that draws it.
    VEC3 position;
    GFX_COLOR color;
    VEC2 uv;
} GFX_VERTEX;

typedef enum {
    GFX_BLEND_NONE,
    GFX_BLEND_ALPHA,
    GFX_BLEND_ADD,
    GFX_BLEND_CUSTOM,
} GFX_BLEND;

typedef enum {
    GFX_BLEND_FACTOR_ZERO,
    GFX_BLEND_FACTOR_ONE,
    GFX_BLEND_FACTOR_SOURCE_ALPHA,
    GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA,
    GFX_BLEND_FACTOR_SOURCE_COLOR,
    GFX_BLEND_FACTOR_INVERSE_SOURCE_COLOR,
    GFX_BLEND_FACTOR_DESTINATION_COLOR,
    GFX_BLEND_FACTOR_INVERSE_DESTINATION_COLOR,
} GFX_BLEND_FACTOR;

typedef enum {
    GFX_TARGET_FORMAT_RGB8,
    GFX_TARGET_FORMAT_RGB565,
} GFX_TARGET_FORMAT;

typedef enum { GFX_CLEAR_COLOR = 1 << 0, GFX_CLEAR_DEPTH = 1 << 1 } GFX_CLEAR;

// Says what a tick keeps of the screen before it, as a Direct3D back buffer
// that is never cleared.
typedef enum {
    GFX_KEEP_NOTHING,
    GFX_KEEP_COLOR,
    GFX_KEEP_COLOR_AND_DEPTH,
} GFX_KEEP;

// Combines the texture color with the vertex color; alpha always
// multiplies. Without a texture, the vertex color is drawn as it is.
typedef enum {
    GFX_COLOR_MODULATE,
    GFX_COLOR_ADD,
} GFX_COLOR_OP;

typedef enum {
    GFX_DEPTH_OFF,
    GFX_DEPTH_LESS_EQUAL,
    GFX_DEPTH_ALWAYS,
} GFX_DEPTH_TEST;

// Picks the texel that a pixel shows: the nearest, or the blend of the four
// nearest. A tick drawn again at window resolution samples textures drawn
// larger with the output's filter instead.
typedef enum {
    GFX_FILTER_NEAREST,
    GFX_FILTER_LINEAR,
} GFX_FILTER;

// Holds everything that changes how a quad is drawn, apart from its
// texture.
typedef struct {
    GFX_BLEND blend;

    // Selects the source contribution with GFX_BLEND_CUSTOM.
    GFX_BLEND_FACTOR source_factor;

    // Selects the destination contribution with GFX_BLEND_CUSTOM.
    GFX_BLEND_FACTOR destination_factor;
    GFX_COLOR_OP color_op;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;

    // Discards pixels whose alpha rounds to a byte below alpha_ref, as
    // Direct3D's D3DCMP_GREATEREQUAL alpha test; 0 keeps them all.
    uint8_t alpha_ref;

    // Takes one color for the whole quad, shared by its vertices, as DXVK
    // unpacks Direct3D's D3DTA_TFACTOR.
    bool factor_color;

    // Wraps texture coordinates instead of clamping them.
    bool repeat;
    GFX_FILTER filter;
} GFX_STATE;

// Says where linear fog takes its factor, as Direct3D's two fog modes do.
typedef enum {
    // Clamps the factor at each vertex, then interpolates it, as
    // D3DRS_FOGVERTEXMODE.
    GFX_FOG_PER_VERTEX,
    // Clamps the factor at each pixel, from its interpolated depth, as
    // D3DRS_FOGTABLEMODE.
    GFX_FOG_PER_PIXEL,
} GFX_FOG_MODE;

typedef struct {
    bool enabled;
    GFX_FOG_MODE mode;
    float begin;

    // The view-space depth.
    float end;
    GFX_COLOR color;
} GFX_FOG;

// Places drawing on the logical screen. Positions go through view and then
// projection as row vectors; viewport maps the result to logical-screen
// pixels and clips to it.
typedef struct {
    MAT4 view;
    MAT4 projection;
    VIEWPORT viewport;
    GFX_FOG fog;

    // Takes positions as Direct3D's pre-transformed vertices, in
    // logical-screen pixels with pixel centers at integers; the projection
    // then gives only the depth.
    bool pretransformed;

    // Moves projected positions by this many logical-screen pixels in x.
    float offset_x;

    // Moves projected positions by this many logical-screen pixels in y.
    float offset_y;

    // Identifies the view across ticks, for blending; 0 never blends.
    uint32_t id;
} GFX_VIEW;

// Describes a 2D sprite's placement so that rotation and scale blend
// exactly between ticks.
typedef struct {
    // The center, in logical-screen pixels.
    VEC2 center;
    VEC2 scale;

    // Turns around center, in radians: a positive angle turns +x toward -y.
    float rotation;
} GFX_MOTION;

// Says what moves a quad between ticks, apart from its view. The renderer
// copies what the pointers point at.
typedef struct {
    // Takes the quad's vertices from their own space to the view's, as
    // D3DTS_WORLD does, or nullptr when they are in the view's space.
    const MAT4 *world;

    // Blends a 2D sprite's center, scale and rotation, as Gfx_DrawSprite
    // does, or nullptr. Not used with a world.
    const GFX_MOTION *motion;

    // Gives the scroll that the vertices' texture coordinates include, or
    // nullptr. Blending moves only this part of them; any other change of
    // the coordinates snaps.
    const VEC2 *uv_scroll;

    // Identifies the quad across ticks, as Gfx_DrawQuad's id does.
    uint64_t id;
} GFX_OBJECT;

typedef struct {
    int32_t width;

    // The window's height in pixels.
    int32_t height;

    // Scales by whole multiples when they fit.
    bool integer_scale;
    GFX_COLOR border;

    // Samples the screen where it is scaled to the window.
    GFX_FILTER filter;
} GFX_OUTPUT;
