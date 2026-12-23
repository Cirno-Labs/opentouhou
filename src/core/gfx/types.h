#pragma once

#include "core/base/types.h"
#include "core/math/mat4.h"

// Shared types for the renderer: the opaque texture handle, and the
// color and rectangle types gfx/ calls take and return.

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
    VEC3 position; // in the space of the view that draws it
    GFX_COLOR color;
    VEC2 uv;
} GFX_VERTEX;

typedef enum {
    GFX_BLEND_NONE,
    GFX_BLEND_ALPHA,
    GFX_BLEND_ADD,
} GFX_BLEND;

typedef enum { GFX_CLEAR_COLOR = 1 << 0, GFX_CLEAR_DEPTH = 1 << 1 } GFX_CLEAR;

// What a tick keeps of the screen before it: nothing, its color, or its
// color and depth, as a Direct3D back buffer that is never cleared.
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

// Picks the texel that a pixel shows: the nearest, as the original's
// sprites need, or the blend of the four nearest, which keeps thin lines of
// a texture drawn smaller than its size. A window that draws a tick again
// at its own resolution samples textures that it draws larger with the
// output's filter instead.
typedef enum {
    GFX_FILTER_NEAREST,
    GFX_FILTER_LINEAR,
} GFX_FILTER;

// Holds everything that changes how a quad is drawn, apart from its
// texture. Small and plain, so a backend can build one pipeline per state.
typedef struct {
    GFX_BLEND blend;
    GFX_COLOR_OP color_op;
    GFX_DEPTH_TEST depth_test;
    bool depth_write;
    // Discards pixels whose alpha rounds to a byte below alpha_ref, as
    // Direct3D's D3DCMP_GREATEREQUAL alpha test; 0 keeps them all.
    uint8_t alpha_ref;
    // Takes one color for the whole quad, as Direct3D's D3DTA_TFACTOR,
    // each byte times the float nearest 1/255 as DXVK unpacks it, not
    // divided by 255. The quad's vertices share that color.
    bool factor_color;
    bool repeat; // texture coordinates wrap instead of clamping
    GFX_FILTER filter;
} GFX_STATE;

// Where linear fog takes its factor, as Direct3D's two fog modes.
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
    float end; // view-space depth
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
    // Takes positions as Direct3D's pre-transformed vertices: x and y in
    // logical-screen pixels with pixel centers at integers. The backend
    // maps them to viewport as DXVK does, with its half-pixel shift; the
    // projection then only gives the depth.
    bool pretransformed;
    // Moves projected positions by this many logical-screen pixels, as
    // DXVK's viewport moves them by half a pixel.
    float offset_x;
    float offset_y;
    // Stays the same across ticks; 0 is never blended. A view blends with
    // the view of the tick before that has its id, viewport, offset and
    // pretransformed, or, when its id has one such key in both ticks, with
    // the view of that id. Two views of one tick that share all of these
    // but differ in the rest blend with none.
    uint32_t id;
} GFX_VIEW;

// Describes a 2D sprite's placement so that rotation and scale blend
// exactly between ticks.
typedef struct {
    VEC2 center; // logical-screen pixels
    VEC2 scale;
    // Turns around center, in radians: a positive angle turns +x toward
    // -y, as x' = x cos + y sin, y' = -x sin + y cos.
    float rotation;
} GFX_MOTION;

// Says what moves a quad between ticks, apart from its view. The pointers
// may be to locals: the renderer copies what they point at.
typedef struct {
    // Takes the quad's vertices from their own space to the view's, as
    // D3DTS_WORLD does, or nullptr when they are in the view's space.
    const MAT4 *world;
    // Blends a 2D sprite's center, scale and rotation, as Gfx_DrawSprite
    // does, or nullptr. Not used with a world.
    const GFX_MOTION *motion;
    // Gives the scroll that the vertices' texture coordinates include, or
    // nullptr. Interpolation blends only this part of them, when both ticks
    // give one: with the state's repeat, across a wrap by the nearest whole
    // repeat. Any other change of the coordinates snaps.
    const VEC2 *uv_scroll;
    // Identifies the quad across ticks, as Gfx_DrawQuad's id does.
    uint64_t id;
} GFX_OBJECT;

typedef struct {
    int32_t width;
    int32_t height; // window pixels
    bool integer_scale; // whole multiples when they fit
    GFX_COLOR border;
    // Samples the screen where it is scaled to the window: the screen
    // image, or the textures that the window draws again.
    GFX_FILTER filter;
} GFX_OUTPUT;
