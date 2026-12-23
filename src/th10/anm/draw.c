#include "th10/anm/draw.h"

#include "th10/anm/lists.h"
#include "th10/anm/texture.h"
#include "th10/anm/vm.h"

#include "core/base/color.h"
#include "core/math/x87.h"
#include "stg/sse.h"

#include <math.h>

typedef struct {
    ANM_CAMERA camera;
    float fade_near;
    float fade_far;
    uint32_t fade_color;
    bool modulate;
    uint32_t modulate_color;
    GFX_BLEND blend; // the blend set last
} M_STATE;

static M_STATE m_State = {
    .modulate_color = COLOR_ARGB(0x80, 0x80, 0x80, 0x80),
    .blend = GFX_BLEND_ALPHA,
};

// The quad that the 3D draws scale to the sprite, in strip order: top
// left, top right, bottom left, bottom right.
static const VEC3 m_Quad[4] = {
    { -128.0f, -128.0f, 0.0f },
    { 128.0f, -128.0f, 0.0f },
    { -128.0f, 128.0f, 0.0f },
    { 128.0f, 128.0f, 0.0f },
};

static const int32_t m_StripCorners[4] = { 0, 1, 3, 2 };

static GFX_COLOR M_Unpack(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        (uint8_t)(color >> 24),
    };
}

// Returns the color vm draws in, before any modulation.
static uint32_t M_RawColor(const ANM_VM *const vm)
{
    return vm->use_color2 ? vm->color2 : vm->color;
}

static uint32_t M_Modulate(const uint32_t color)
{
    if (!m_State.modulate) {
        return color;
    }
    uint32_t modulated = 0;
    for (int32_t shift = 0; shift < 32; shift += 8) {
        const uint32_t value = (color >> shift) & 0xffu;
        const uint32_t factor = (m_State.modulate_color >> shift) & 0xffu;
        uint32_t channel = value * factor >> 7;
        if (channel >= 0x100) {
            channel = 0xff;
        }
        modulated |= channel << shift;
    }
    return modulated;
}

// Returns the blend of vm: blend modes 2 and 3 keep the one set last.
static GFX_BLEND M_Blend(const ANM_VM *const vm)
{
    if (vm->blend_mode == ANM_BLEND_ALPHA) {
        m_State.blend = GFX_BLEND_ALPHA;
    } else if (vm->blend_mode == ANM_BLEND_ADD) {
        m_State.blend = GFX_BLEND_ADD;
    }
    return m_State.blend;
}

static GFX_FILTER M_Filter(const ANM_VM *const vm)
{
    return vm->point_filter ? GFX_FILTER_NEAREST : GFX_FILTER_LINEAR;
}

static bool M_Visible(const ANM_VM *const vm)
{
    return vm->shown && vm->visible && (vm->color >> 24) != 0
        && vm->sprite_data != nullptr && vm->sprite_data->texture >= 0
        && Anm_GetTexture(vm->sprite_data->texture) != nullptr;
}

// Returns the id of quad n of a draw of vm, or 0 when it does not blend.
static uint64_t M_Id(
    const ANM_VM *const vm, const ANM_DRAW *const draw, const uint32_t n)
{
    if (!draw->interpolate || vm->presentation_generation == 0) {
        return 0;
    }
    return ((uint64_t)vm->presentation_generation << 32) | (draw->part + n);
}

// Returns where vm is: its position, offset and origin summed.
static VEC3 M_Position(const ANM_VM *const vm)
{
    return (VEC3) {
        vm->origin.x + vm->pos_offset.x + vm->pos.x,
        vm->origin.y + vm->pos_offset.y + vm->pos.y,
        vm->origin.z + vm->pos_offset.z + vm->pos.z,
    };
}

// Draws the quad of positions (strip order) with colors, through world
// when it is not nullptr.
static void M_Record(
    const ANM_VM *const vm, const ANM_DRAW *const draw,
    const GFX_VIEW *const view, const VEC3 positions[4],
    const GFX_COLOR colors[4], const VEC2 uv0, const VEC2 uv1,
    const MAT4 *const world, const GFX_MOTION *const motion)
{
    const GFX_VERTEX vertices[4] = {
        { positions[0], colors[0], { uv0.x, uv0.y } },
        { positions[1], colors[1], { uv1.x, uv0.y } },
        { positions[3], colors[3], { uv1.x, uv1.y } },
        { positions[2], colors[2], { uv0.x, uv1.y } },
    };
    const GFX_STATE state = {
        .blend = M_Blend(vm),
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write,
        .alpha_ref = ANM_ALPHA_REF,
        // The original colors its quads drawn through D3DTS_WORLD with
        // D3DTA_TFACTOR.
        .factor_color = world != nullptr,
        .repeat = true,
        .filter = M_Filter(vm),
    };
    const VEC2 uv_scroll = { vm->uv_scroll_x, vm->uv_scroll_y };
    const GFX_OBJECT object = {
        .world = world,
        .motion = motion,
        .uv_scroll = &uv_scroll,
        .id = M_Id(vm, draw, 0),
    };
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    Gfx_SetView(view);
    Gfx_DrawObject(&state, texture, vertices, &object);
}

// Moves positions by the camera's origin, rounds their edges to pixels
// when round is set, and draws them unless they are outside the viewport.
// colors is nullptr for vm's color.
static void M_Submit(
    const ANM_VM *const vm, const ANM_DRAW *const draw, VEC3 positions[4],
    const bool round, const GFX_COLOR *const colors, GFX_MOTION *const motion)
{
    const VEC2 origin = m_State.camera.origin;
    for (int32_t i = 0; i < 4; i++) {
        positions[i].x += origin.x;
        positions[i].y += origin.y;
    }
    if (round) {
        const float x0 = X87_Rint(positions[0].x) - 0.5f;
        const float x1 = X87_Rint(positions[1].x) - 0.5f;
        const float y0 = X87_Rint(positions[0].y) - 0.5f;
        const float y1 = X87_Rint(positions[2].y) - 0.5f;
        positions[0].x = positions[2].x = x0;
        positions[1].x = positions[3].x = x1;
        positions[0].y = positions[1].y = y0;
        positions[2].y = positions[3].y = y1;
    }
    float min_x = positions[0].x;
    float max_x = positions[0].x;
    float min_y = positions[0].y;
    float max_y = positions[0].y;
    for (int32_t i = 1; i < 4; i++) {
        min_x = positions[i].x < min_x ? positions[i].x : min_x;
        max_x = positions[i].x > max_x ? positions[i].x : max_x;
        min_y = positions[i].y < min_y ? positions[i].y : min_y;
        max_y = positions[i].y > max_y ? positions[i].y : max_y;
    }
    const VIEWPORT *const viewport = &draw->view.viewport;
    if (max_x < viewport->x || viewport->y > max_y
        || viewport->x + viewport->width < min_x
        || viewport->y + viewport->height < min_y) {
        return;
    }
    if (motion != nullptr) {
        motion->center.x += origin.x;
        motion->center.y += origin.y;
    }
    GFX_COLOR own[4];
    if (colors == nullptr) {
        const GFX_COLOR color = M_Unpack(M_Modulate(M_RawColor(vm)));
        for (int32_t i = 0; i < 4; i++) {
            own[i] = color;
        }
    }
    const ANM_SPRITE *const sprite = vm->sprite_data;
    const VEC2 uv0 = {
        sprite->u0 + vm->uv_scroll_x,
        sprite->v0 + vm->uv_scroll_y,
    };
    const VEC2 uv1 = {
        sprite->u1 + vm->uv_scroll_x,
        sprite->v1 + vm->uv_scroll_y,
    };
    M_Record(
        vm, draw, &draw->view, positions, colors != nullptr ? colors : own, uv0,
        uv1, nullptr, motion);
}

// Returns the left (x) or top (y) edge of a span of size anchored at
// position, relative to it, as ANM_ANCHOR says.
static float M_AnchorStart(const uint8_t anchor, const float size)
{
    switch (anchor) {
    case ANM_ANCHOR_START:
        return 0.0f;
    case ANM_ANCHOR_END:
        return -size;
    default:
        return size * -0.5f;
    }
}

// Writes the corners of a w by h sprite anchored at center, turned by the
// angle of sine and cosine.
static void M_Corners(
    const ANM_VM *const vm, VEC3 positions[4], const float w, const float h,
    const float sine, const float cosine, const VEC3 center)
{
    const float x0 = M_AnchorStart(vm->anchor_x, w);
    const float y0 = M_AnchorStart(vm->anchor_y, h);
    const float xs[4] = { x0, x0 + w, x0, x0 + w };
    const float ys[4] = { y0, y0, y0 + h, y0 + h };
    for (int32_t i = 0; i < 4; i++) {
        positions[i] = (VEC3) {
            xs[i] * cosine - ys[i] * sine + center.x,
            xs[i] * sine + ys[i] * cosine + center.y,
            center.z,
        };
    }
}

// Draws modes 0 and 2. Mode 0 floors a centered edge and rounds the
// others; mode 2 takes its z from the origin's y, as the original does.
static void M_DrawUnrotated(
    const ANM_VM *const vm, const ANM_DRAW *const draw, const bool round)
{
    const float w = vm->sprite_width * vm->scale_x;
    const float h = vm->sprite_height * vm->scale_y;
    const VEC3 at = M_Position(vm);
    float x0 = at.x + M_AnchorStart(vm->anchor_x, w);
    float y0 = at.y + M_AnchorStart(vm->anchor_y, h);
    if (round && vm->anchor_x == ANM_ANCHOR_CENTER) {
        x0 = floorf(x0);
    }
    if (round && vm->anchor_y == ANM_ANCHOR_CENTER) {
        y0 = floorf(y0);
    }
    const float z = round ? at.z : vm->origin.y + vm->pos_offset.z + vm->pos.z;
    VEC3 positions[4] = {
        { x0, y0, z },
        { x0 + w, y0, z },
        { x0, y0 + h, z },
        { x0 + w, y0 + h, z },
    };
    M_Submit(vm, draw, positions, round, nullptr, nullptr);
}

static void M_DrawRotated(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    if (vm->rotation.z == 0.0f) {
        M_DrawUnrotated(vm, draw, false);
        return;
    }
    float sine = 0.0f;
    float cosine = 0.0f;
    X87_SinCos(vm->rotation.z, &sine, &cosine);
    const float w = vm->sprite_width * vm->scale_x;
    const float h = vm->sprite_height * vm->scale_y;
    const VEC3 at = M_Position(vm);
    VEC3 positions[4];
    M_Corners(vm, positions, w, h, sine, cosine, at);
    VEC3 middle = { 0.0f, 0.0f, 0.0f };
    for (int32_t i = 0; i < 4; i++) {
        middle = Vec3_Add(middle, positions[i]);
    }
    GFX_MOTION motion = {
        .center = { middle.x * 0.25f, middle.y * 0.25f },
        .scale = { vm->scale_x, vm->scale_y },
        .rotation = -vm->rotation.z,
    };
    M_Submit(vm, draw, positions, false, nullptr, &motion);
}

static VEC3 M_Project(const VEC3 v, const MAT4 *const world)
{
    const GFX_VIEW *const camera = &m_State.camera.view;
    return Sse_Vec3Project(
        v, &camera->viewport, &camera->projection, &camera->view, world);
}

// Writes the corners of vm about its projected position, sized by the
// projected length of the camera's right vector. Returns false when the
// projected depth is outside 0 to 1.
static bool M_ProjectCenter(const ANM_VM *const vm, VEC3 positions[4])
{
    const VEC3 at = M_Position(vm);
    MAT4 world = Mat4_Identity();
    world.m[3][0] = at.x;
    world.m[3][1] = at.y;
    world.m[3][2] = at.z;
    const VEC3 center = M_Project((VEC3) {}, &world);
    if (center.z < 0.0f || center.z > 1.0f) {
        return false;
    }
    const VEC3 edge = M_Project(m_State.camera.right, &world);
    const float half = Vec3_Length(Vec3_Sub(edge, center)) * 0.5f;
    const float w = vm->scale_x * vm->sprite_width * half;
    const float h = vm->scale_y * vm->sprite_height * half;
    float sine = 0.0f;
    float cosine = 0.0f;
    X87_SinCos(vm->rotation.z, &sine, &cosine);
    M_Corners(vm, positions, w, h, sine, cosine, center);
    return true;
}

static MAT4 M_Rotation(const int32_t axis, const float angle)
{
    MAT4 rotation = Mat4_Identity();
    float sine = 0.0f;
    float cosine = 0.0f;
    X87_SinCos(angle, &sine, &cosine);
    const int32_t a = (axis + 1) % 3;
    const int32_t b = (axis + 2) % 3;
    rotation.m[a][a] = cosine;
    rotation.m[a][b] = sine;
    rotation.m[b][a] = -sine;
    rotation.m[b][b] = cosine;
    return rotation;
}

// Rebuilds vm's draw matrix from its matrix, scale and rotation after
// either changed.
static void M_RefreshDrawMatrix(ANM_VM *const vm)
{
    if (!vm->scale_changed && !vm->rotation_changed) {
        return;
    }
    vm->draw_matrix = vm->matrix;
    vm->draw_matrix.m[0][0] *= vm->scale_x;
    vm->draw_matrix.m[1][1] *= vm->scale_y;
    vm->scale_changed = false;
    const float angles[3] = { vm->rotation.x, vm->rotation.y, vm->rotation.z };
    for (int32_t axis = 0; axis < 3; axis++) {
        if (angles[axis] != 0.0f) {
            const MAT4 rotation = M_Rotation(axis, angles[axis]);
            vm->draw_matrix = Mat4_Multiply(&vm->draw_matrix, &rotation);
        }
    }
    vm->rotation_changed = false;
}

// Projects vm's anchored quad through its draw matrix into positions, and
// returns the world matrix it went through.
static MAT4 M_ProjectQuad(ANM_VM *const vm, VEC3 positions[4])
{
    M_RefreshDrawMatrix(vm);
    const VEC3 at = M_Position(vm);
    MAT4 world = vm->draw_matrix;
    world.m[3][0] += at.x;
    world.m[3][1] += at.y;
    world.m[3][2] = at.z;
    const float x0 = M_AnchorStart(vm->anchor_x, 256.0f);
    const float y0 = M_AnchorStart(vm->anchor_y, 256.0f);
    const VEC3 corners[4] = {
        { x0, y0, 0.0f },
        { x0 + 256.0f, y0, 0.0f },
        { x0, y0 + 256.0f, 0.0f },
        { x0 + 256.0f, y0 + 256.0f, 0.0f },
    };
    for (int32_t i = 0; i < 4; i++) {
        positions[i] = M_Project(corners[i], &world);
    }
    return world;
}

// Returns the fraction of the distance fade at distance, 0 up to near.
static float M_Fade(const float distance)
{
    if (m_State.fade_near >= distance) {
        return 0.0f;
    }
    const float span = m_State.fade_near - m_State.fade_far;
    return (m_State.fade_near - distance) / span;
}

// Moves the RGB of color toward the fade color by fade, keeping its alpha.
static uint32_t M_FadeRgb(const uint32_t color, const float fade)
{
    uint32_t faded = color & 0xff000000u;
    for (int32_t shift = 0; shift < 24; shift += 8) {
        const uint8_t value = (uint8_t)(color >> shift);
        const uint8_t target = (uint8_t)(m_State.fade_color >> shift);
        const float delta = (float)((int32_t)value - (int32_t)target) * fade;
        const uint8_t channel = (uint8_t)(value - (uint8_t)(int32_t)delta);
        faded |= (uint32_t)channel << shift;
    }
    return faded;
}

static void M_DrawProjectedFaded(
    const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    VEC3 positions[4];
    if (!M_ProjectCenter(vm, positions)) {
        return;
    }
    const uint32_t color = M_Modulate(M_RawColor(vm));
    const VEC3 delta = Vec3_Sub(M_Position(vm), Anm_GetStageView()->position);
    const float fade = M_Fade(Vec3_Length(delta));
    if (fade >= 1.0f) {
        return;
    }
    uint32_t faded = color;
    if (fade > 0.0f) {
        faded = M_FadeRgb(color, fade) & 0x00ffffffu;
        const float alpha = (1.0f - fade) * (float)(color >> 24);
        faded |= (uint32_t)(uint8_t)(int32_t)alpha << 24;
    }
    const GFX_COLOR rgba = M_Unpack(faded);
    const GFX_COLOR colors[4] = { rgba, rgba, rgba, rgba };
    M_Submit(vm, draw, positions, false, colors, nullptr);
}

static void M_DrawProjected3DFaded(ANM_VM *const vm, const ANM_DRAW *const draw)
{
    VEC3 positions[4];
    const MAT4 world = M_ProjectQuad(vm, positions);
    const uint32_t color = M_RawColor(vm);
    GFX_COLOR colors[4];
    for (int32_t i = 0; i < 4; i++) {
        const VEC3 corner = Mat4_TransformCoord(m_Quad[i], &world);
        const VEC3 delta = Vec3_Sub(corner, Anm_GetStageView()->position);
        const float fade = M_Fade(Vec3_Length(delta));
        uint32_t faded = color;
        if (fade >= 1.0f) {
            faded = (m_State.fade_color & 0x00ffffffu) | (color & 0xff000000u);
        } else if (fade > 0.0f) {
            faded = M_FadeRgb(color, fade);
        }
        colors[i] = M_Unpack(faded);
    }
    M_Submit(vm, draw, positions, false, colors, nullptr);
}

// Returns how far the world draw moves a quad of half size half for
// anchor: the other way from the 2D draws.
static float M_WorldShift(const uint8_t anchor, const float half)
{
    switch (anchor) {
    case ANM_ANCHOR_START:
        return -half;
    case ANM_ANCHOR_END:
        return half;
    default:
        return 0.0f;
    }
}

// Draws vm's quad through the camera's matrices, as the original draws it
// through D3DTS_WORLD.
static void M_DrawWorld(ANM_VM *const vm, const ANM_DRAW *const draw)
{
    M_RefreshDrawMatrix(vm);
    const VEC3 at = M_Position(vm);
    const float half_w = fabsf(vm->sprite_width * vm->scale_x * 0.5f);
    const float half_h = fabsf(vm->sprite_height * vm->scale_y * 0.5f);
    MAT4 world = vm->draw_matrix;
    world.m[3][0] = at.x + M_WorldShift(vm->anchor_x, half_w);
    world.m[3][1] = at.y + M_WorldShift(vm->anchor_y, half_h);
    world.m[3][2] = at.z;
    const VEC2 uv0 = {
        vm->sprite_data->u0 + vm->uv_scroll_x,
        vm->sprite_data->v0 + vm->uv_scroll_y,
    };
    const VEC2 uv1 = {
        vm->size_matrix.m[0][0] + uv0.x,
        vm->size_matrix.m[1][1] + uv0.y,
    };
    GFX_VIEW view = GfxView_OffsetPixels(&m_State.camera.view, 0.5f, 0.5f);
    view.id = ANM_VIEW_WORLD;
    const GFX_COLOR color = M_Unpack(M_Modulate(M_RawColor(vm)));
    const GFX_COLOR colors[4] = { color, color, color, color };
    M_Record(vm, draw, &view, m_Quad, colors, uv0, uv1, &world, nullptr);
}

// Draws the strip that the script built, its positions in screen pixels.
static void M_DrawStrip(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    const int32_t count = vm->int_vars[0] * 2;
    if (vm->strip == nullptr || count < 4) {
        return;
    }
    const GFX_STATE state = {
        .blend = M_Blend(vm),
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write,
        .alpha_ref = ANM_ALPHA_REF,
        .repeat = true,
        .filter = M_Filter(vm),
    };
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    // The vertices' texture coordinates include vm's scroll.
    const VEC2 uv_scroll = { vm->uv_scroll_x, vm->uv_scroll_y };
    Gfx_SetView(&draw->view);
    // Each quad is two triangles of the strip, in perimeter order.
    for (int32_t i = 0; i + 4 <= count; i += 2) {
        GFX_VERTEX quad[4];
        for (int32_t c = 0; c < 4; c++) {
            const ANM_VERTEX *const from = &vm->strip[i + m_StripCorners[c]];
            quad[c] = (GFX_VERTEX) {
                from->pos,
                M_Unpack(from->color),
                { from->u, from->v },
            };
        }
        const GFX_OBJECT object = {
            .uv_scroll = &uv_scroll,
            .id = M_Id(vm, draw, (uint32_t)i / 2),
        };
        Gfx_DrawObject(&state, texture, quad, &object);
    }
}

// Draws vm's ring as a triangle fan around its first vertex.
static void M_DrawRing(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    const ANM_SPRITE *const sprite = vm->sprite_data;
    if (vm->ring == nullptr || sprite == nullptr || sprite->texture < 0) {
        return;
    }
    GFX_TEXTURE *const texture = Anm_GetTexture(sprite->texture);
    if (texture == nullptr) {
        return;
    }
    const GFX_STATE state = {
        .blend = M_Blend(vm),
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .alpha_ref = ANM_ALPHA_REF,
        .repeat = true,
        .filter = M_Filter(vm),
    };
    const ANM_VERTEX *const vertices = vm->ring->vertices;
    const int32_t count = ANM_RING_SPOKES + 2;
    Gfx_SetView(&draw->view);
    // Each quad is two triangles of the fan, split along the diagonal
    // from the center, so the fan keeps its shape where it is not convex.
    for (int32_t i = 1; i + 1 < count; i += 2) {
        const int32_t last = i + 2 < count ? i + 2 : i + 1;
        const int32_t corners[4] = { i, 0, last, i + 1 };
        GFX_VERTEX quad[4];
        for (int32_t c = 0; c < 4; c++) {
            const ANM_VERTEX *const from = &vertices[corners[c]];
            quad[c] = (GFX_VERTEX) {
                from->pos,
                M_Unpack(from->color),
                { from->u, from->v },
            };
        }
        Gfx_DrawQuad(&state, texture, quad, M_Id(vm, draw, (uint32_t)i / 2));
    }
}

ANM_DRAW Anm_GetScreenDraw(void)
{
    ANM_DRAW draw = {
        .view = GfxView_GetScreen(),
        .depth_test = GFX_DEPTH_ALWAYS,
        .depth_write = true,
    };
    draw.view.pretransformed = true;
    draw.view.id = ANM_VIEW_SCREEN;
    return draw;
}

GFX_VIEW Anm_GetScreenView(const VIEWPORT viewport, const uint32_t id)
{
    GFX_VIEW view = GfxView_GetScreen();
    const float depth = viewport.max_z - viewport.min_z;
    view.projection = Mat4_Identity();
    view.projection.m[0][0] = 2.0f / viewport.width;
    view.projection.m[1][1] = -2.0f / viewport.height;
    view.projection.m[2][2] = depth != 0.0f ? 1.0f / depth : 1.0f;
    view.projection.m[3][0] = -2.0f * viewport.x / viewport.width - 1.0f;
    view.projection.m[3][1] = 2.0f * viewport.y / viewport.height + 1.0f;
    view.projection.m[3][2] = depth != 0.0f ? -viewport.min_z / depth : 0.0f;
    view.viewport = viewport;
    view.pretransformed = true;
    view.id = id;
    return view;
}

void Anm_DrawRect(const GFX_RECT rect, const uint32_t color)
{
    const VEC2 top_left = { (float)rect.x, (float)rect.y };
    const VEC2 bottom_right = {
        (float)(rect.x + rect.width),
        (float)(rect.y + rect.height),
    };
    Anm_DrawBox(top_left, bottom_right, color);
}

void Anm_DrawBox(const VEC2 min, const VEC2 max, const uint32_t color)
{
    const float x0 = min.x;
    const float y0 = min.y;
    const float x1 = max.x;
    const float y1 = max.y;
    const GFX_COLOR rgba = {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        (uint8_t)(color >> 24),
    };
    const GFX_VERTEX vertices[4] = {
        { { x0, y0, 0.0f }, rgba, {} },
        { { x1, y0, 0.0f }, rgba, {} },
        { { x1, y1, 0.0f }, rgba, {} },
        { { x0, y1, 0.0f }, rgba, {} },
    };
    GFX_VIEW view = GfxView_GetScreen();
    view.pretransformed = true;
    view.id = ANM_VIEW_SCREEN;
    Gfx_SetView(&view);
    Gfx_DrawQuad(
        &(GFX_STATE) { .blend = GFX_BLEND_ALPHA, .alpha_ref = ANM_ALPHA_REF },
        nullptr, vertices, 0);
}

void Anm_SetCamera(const ANM_CAMERA *const camera)
{
    m_State.camera = *camera;
}

void Anm_SetDistanceFade(
    const float near, const float far, const uint32_t color)
{
    m_State.fade_near = near;
    m_State.fade_far = far;
    m_State.fade_color = color;
}

void Anm_SetColorModulation(const uint32_t color)
{
    m_State.modulate = true;
    m_State.modulate_color = color;
}

void Anm_ResetColorModulation(void)
{
    m_State.modulate = false;
    m_State.modulate_color = COLOR_ARGB(0x80, 0x80, 0x80, 0x80);
}

void Anm_DrawSprite(ANM_VM *const vm, const ANM_DRAW *const draw)
{
    if (vm->draw_mode == ANM_DRAW_MODE_RING) {
        M_DrawRing(vm, draw);
        return;
    }
    if (!M_Visible(vm)) {
        return;
    }
    VEC3 positions[4];
    switch (vm->draw_mode) {
    case ANM_DRAW_MODE_UNROTATED:
        M_DrawUnrotated(vm, draw, true);
        break;
    case ANM_DRAW_MODE_UNROTATED_NO_ROUND:
        M_DrawUnrotated(vm, draw, false);
        break;
    case ANM_DRAW_MODE_ROTATED:
    case ANM_DRAW_MODE_ROTATED_ALT:
        M_DrawRotated(vm, draw);
        break;
    case ANM_DRAW_MODE_PROJECTED:
        if (M_ProjectCenter(vm, positions)) {
            M_Submit(vm, draw, positions, false, nullptr, nullptr);
        }
        break;
    case ANM_DRAW_MODE_PROJECTED_3D:
        M_ProjectQuad(vm, positions);
        M_Submit(vm, draw, positions, false, nullptr, nullptr);
        break;
    case ANM_DRAW_MODE_PROJECTED_FADED:
        M_DrawProjectedFaded(vm, draw);
        break;
    case ANM_DRAW_MODE_PROJECTED_3D_FADED:
        M_DrawProjected3DFaded(vm, draw);
        break;
    case ANM_DRAW_MODE_WORLD:
        M_DrawWorld(vm, draw);
        break;
    case ANM_DRAW_MODE_STRIP:
        M_DrawStrip(vm, draw);
        break;
    default:
        break;
    }
}

void Anm_DrawLayer(const int32_t layer, const ANM_DRAW *const draw)
{
    for (ANM_VM *vm = Anm_GetLayer(layer); vm != nullptr;
         vm = vm->next_in_layer) {
        if (vm->removing) {
            continue;
        }
        if (vm->on_draw != nullptr) {
            vm->on_draw(vm);
        }
        Anm_DrawSprite(vm, draw);
    }
}
