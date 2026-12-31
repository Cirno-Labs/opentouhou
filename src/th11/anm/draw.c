#include "th11/anm/draw.h"

#include "th11/anm/lists.h"
#include "th11/anm/texture.h"
#include "th11/anm/vm.h"
#include "th11/d3dx.h"

#include "core/base/color.h"
#include "core/math/x87.h"

#include <math.h>

typedef struct {
    ANM_CAMERA camera;
    float fade_near;
    float fade_far;
    uint32_t fade_color;
    bool modulate;
    uint32_t modulate_color;
    GFX_BLEND_FACTOR source;
    GFX_BLEND_FACTOR destination;
    const ANM_SPRITE *world_sprite;
    VEC2 world_uv0;
    VEC2 world_uv1;
    ANM_DRAW callback_draw;
    bool depth_write;
    bool viewport_overridden;
    VIEWPORT viewport;
} M_STATE;

static M_STATE m_State = {
    .modulate_color = COLOR_ARGB(0x80, 0x80, 0x80, 0x80),
    .depth_write = true,
    .source = GFX_BLEND_FACTOR_SOURCE_ALPHA,
    .destination = GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA,
};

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

static void M_Blend(const ANM_VM *const vm)
{
    switch (vm->blend_mode) {
    case ANM_BLEND_ALPHA:
        m_State.source = GFX_BLEND_FACTOR_SOURCE_ALPHA;
        m_State.destination = GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA;
        break;
    case ANM_BLEND_ADD:
        m_State.source = GFX_BLEND_FACTOR_SOURCE_ALPHA;
        m_State.destination = GFX_BLEND_FACTOR_ONE;
        break;
    case ANM_BLEND_SUBTRACT:
        m_State.source = GFX_BLEND_FACTOR_ZERO;
        m_State.destination = GFX_BLEND_FACTOR_INVERSE_SOURCE_COLOR;
        break;
    case ANM_BLEND_REPLACE:
        m_State.source = GFX_BLEND_FACTOR_ONE;
        m_State.destination = GFX_BLEND_FACTOR_ZERO;
        break;
    case ANM_BLEND_INVERSE_DESTINATION:
        m_State.source = GFX_BLEND_FACTOR_INVERSE_DESTINATION_COLOR;
        m_State.destination = GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA;
        break;
    case ANM_BLEND_MULTIPLY:
        m_State.source = GFX_BLEND_FACTOR_DESTINATION_COLOR;
        m_State.destination = GFX_BLEND_FACTOR_ZERO;
        break;
    case ANM_BLEND_INVERSE_SOURCE:
        m_State.source = GFX_BLEND_FACTOR_INVERSE_SOURCE_COLOR;
        m_State.destination = GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA;
        break;
    }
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

static void M_SetView(const GFX_VIEW *const view)
{
    GFX_VIEW physical = *view;
    if (m_State.viewport_overridden) {
        if (physical.pretransformed) {
            physical = Anm_GetScreenView(m_State.viewport, view->id);
            physical.fog = view->fog;
            physical.offset_x = view->offset_x;
            physical.offset_y = view->offset_y;
        } else {
            physical.viewport = m_State.viewport;
        }
    }
    Gfx_SetView(&physical);
}

static uint64_t M_Id(
    const ANM_VM *const vm, const ANM_DRAW *const draw, const uint32_t n)
{
    if (!draw->interpolate || vm->presentation_generation == 0) {
        return 0;
    }
    return ((uint64_t)vm->presentation_generation << 32) | (draw->part + n);
}

static VEC3 M_Position(const ANM_VM *const vm)
{
    return (VEC3) {
        vm->pos_offset.x + vm->pos.x + vm->origin.x,
        vm->pos_offset.y + vm->pos.y + vm->origin.y,
        vm->pos_offset.z + vm->pos.z + vm->origin.z,
    };
}

static void M_Record(
    const ANM_VM *const vm, const ANM_DRAW *const draw,
    const GFX_VIEW *const view, const VEC3 positions[4],
    const GFX_COLOR colors[4], const VEC2 uv0, const VEC2 uv1,
    const MAT4 *const world, const GFX_MOTION *const motion)
{
    const VEC2 screen_uv[4] = {
        { vm->uv[0].x + vm->uv_scroll_x, vm->uv[0].y + vm->uv_scroll_y },
        { vm->uv[1].x + vm->uv_scroll_x, vm->uv[1].y + vm->uv_scroll_y },
        { vm->uv[3].x + vm->uv_scroll_x, vm->uv[3].y + vm->uv_scroll_y },
        { vm->uv[2].x + vm->uv_scroll_x, vm->uv[2].y + vm->uv_scroll_y },
    };
    const VEC2 world_uv[4] = {
        { uv0.x, uv0.y },
        { uv1.x, uv0.y },
        { uv1.x, uv1.y },
        { uv0.x, uv1.y },
    };
    const VEC2 *const uv = world != nullptr ? world_uv : screen_uv;
    const GFX_VERTEX vertices[4] = {
        { positions[0], colors[0], uv[0] },
        { positions[1], colors[1], uv[1] },
        { positions[3], colors[3], uv[2] },
        { positions[2], colors[2], uv[3] },
    };
    M_Blend(vm);
    const GFX_STATE state = {
        .blend = GFX_BLEND_CUSTOM,
        .source_factor = m_State.source,
        .destination_factor = m_State.destination,
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write && m_State.depth_write,
        .alpha_ref = ANM_ALPHA_REF,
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
    M_SetView(view);
    Gfx_DrawObject(&state, texture, vertices, &object);
}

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
    const VIEWPORT *const viewport = m_State.viewport_overridden
        ? &m_State.camera.view.viewport
        : &draw->view.viewport;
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
    const float z = at.z;
    const float x1 = vm->anchor_x == ANM_ANCHOR_END ? at.x : x0 + w;
    const float y1 = vm->anchor_y == ANM_ANCHOR_END ? at.y : y0 + h;
    VEC3 positions[4] = {
        { x0, y0, z },
        { x1, y0, z },
        { x0, y1, z },
        { x1, y1, z },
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
    return D3dx_Vec3Project(v, &m_State.camera.view, world);
}

static bool M_ProjectCenter(const ANM_VM *const vm, VEC3 positions[4])
{
    const VEC3 at = M_Position(vm);
    MAT4 world = Mat4_Identity();
    world.m[3][0] = at.x;
    world.m[3][1] = at.y;
    world.m[3][2] = at.z;
    const VEC3 center = M_Project((VEC3) {}, &world);
    if (!(center.z >= 0.0f && center.z <= 1.0f)) {
        return false;
    }
    const VEC3 edge = M_Project(m_State.camera.right, &world);
    const float half = Vec3_Length(Vec3_Sub(edge, center)) * 0.5f;
    const float w = vm->sprite_width * half * vm->scale_x;
    const float h = half * vm->sprite_height * vm->scale_y;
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

static void M_RefreshDrawMatrix(ANM_VM *const vm)
{
    if (vm->transform_locked || (!vm->scale_changed && !vm->rotation_changed)) {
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
            vm->draw_matrix = D3dx_MatrixMultiply(&vm->draw_matrix, &rotation);
        }
    }
    vm->rotation_changed = false;
}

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

static float M_Fade(const float distance)
{
    if (m_State.camera.fog_start >= distance) {
        return 0.0f;
    }
    const float span = m_State.fade_near - m_State.fade_far;
    return (m_State.camera.fog_start - distance) / span;
}

static uint32_t M_FadeRgb(
    const uint32_t color, const float fade, const bool integer_channels)
{
    uint32_t faded = color & 0xff000000u;
    for (int32_t shift = 0; shift < 24; shift += 8) {
        const uint8_t value = (uint8_t)(color >> shift);
        const VEC3 fog = m_State.camera.fog_color;
        float target = shift == 0 ? fog.z : shift == 8 ? fog.y : fog.x;
        if (integer_channels) {
            target = (float)(int32_t)target;
        }
        const float delta = ((float)value - target) * fade;
        const uint8_t channel = (uint8_t)((int32_t)value - (int32_t)delta);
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
    const VEC3 delta = Vec3_Sub(M_Position(vm), m_State.camera.position);
    const float fade = M_Fade(Vec3_Length(delta));
    if (fade >= 1.0f) {
        return;
    }
    uint32_t faded = color;
    if (fade > 0.0f) {
        faded = M_FadeRgb(color, fade, true) & 0x00ffffffu;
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
        const VEC4 corner = D3dx_Vec3Transform(m_Quad[i], &world);
        const VEC3 delta = Vec3_Sub(
            (VEC3) { corner.x, corner.y, corner.z },
            m_State.camera.fog_position);
        const float fade = M_Fade(Vec3_Length(delta));
        uint32_t faded = color;
        if (fade >= 1.0f) {
            faded = (m_State.fade_color & 0x00ffffffu) | (color & 0xff000000u);
        } else if (fade > 0.0f) {
            faded = M_FadeRgb(color, fade, false);
        }
        colors[i] = M_Unpack(faded);
    }
    M_Submit(vm, draw, positions, false, colors, nullptr);
}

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
    // Tests uv_scroll_x twice, so a scroll in v alone keeps the texture
    // transform bound before.
    if (m_State.world_sprite != vm->sprite_data || vm->uv_scroll_x != 0.0f
        || vm->uv_scroll_x != 0.0f) {
        m_State.world_sprite = vm->sprite_data;
        m_State.world_uv0 = (VEC2) {
            vm->uv[0].x + vm->uv_scroll_x,
            vm->uv[0].y + vm->uv_scroll_y,
        };
        m_State.world_uv1 = (VEC2) {
            vm->size_matrix.m[0][0] + m_State.world_uv0.x,
            vm->size_matrix.m[1][1] + m_State.world_uv0.y,
        };
    }
    const VEC2 uv0 = m_State.world_uv0;
    const VEC2 uv1 = m_State.world_uv1;
    GFX_VIEW view = GfxView_OffsetPixels(&m_State.camera.view, 0.5f, 0.5f);
    view.id = m_State.camera.view.id;
    const GFX_COLOR color = M_Unpack(M_Modulate(M_RawColor(vm)));
    const GFX_COLOR colors[4] = { color, color, color, color };
    M_Record(vm, draw, &view, m_Quad, colors, uv0, uv1, &world, nullptr);
}

static void M_DrawStrip(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    const int32_t count = vm->int_vars[0] * 2;
    if (vm->strip == nullptr || count < 4 || count / 2 > vm->strip_capacity) {
        return;
    }
    M_Blend(vm);
    const GFX_STATE state = {
        .blend = GFX_BLEND_CUSTOM,
        .source_factor = m_State.source,
        .destination_factor = m_State.destination,
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write && m_State.depth_write,
        .alpha_ref = ANM_ALPHA_REF,
        .repeat = true,
        .filter = M_Filter(vm),
    };
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    const VEC2 uv_scroll = { vm->uv_scroll_x, vm->uv_scroll_y };
    M_SetView(&draw->view);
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
    M_Blend(vm);
    const GFX_STATE state = {
        .blend = GFX_BLEND_CUSTOM,
        .source_factor = m_State.source,
        .destination_factor = m_State.destination,
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .alpha_ref = ANM_ALPHA_REF,
        .repeat = true,
        .filter = M_Filter(vm),
    };
    const ANM_VERTEX *const vertices = vm->ring->vertices;
    const int32_t count = ANM_RING_SPOKES + 2;
    M_SetView(&draw->view);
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

static void M_DrawFan(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    if (vm->strip == nullptr || vm->int_vars[0] < 2
        || vm->int_vars[0] > vm->strip_capacity) {
        return;
    }
    const int32_t count = vm->int_vars[0] * 2;
    M_Blend(vm);
    const GFX_STATE state = {
        .blend = GFX_BLEND_CUSTOM,
        .source_factor = m_State.source,
        .destination_factor = m_State.destination,
        .depth_test = draw->depth_test,
        .alpha_ref = ANM_ALPHA_REF,
        .repeat = true,
        .filter = M_Filter(vm),
    };
    m_State.depth_write = false;
    M_SetView(&draw->view);
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    for (int32_t i = 1; i + 1 < count; i += 2) {
        const int32_t corners[4] = {
            i,
            0,
            i + 2 < count ? i + 2 : i + 1,
            i + 1,
        };
        GFX_VERTEX quad[4];
        for (int32_t c = 0; c < 4; c++) {
            const ANM_VERTEX *const from = &vm->strip[corners[c]];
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

void Anm_DrawSolidBox(
    const VEC2 min, const VEC2 max, const uint32_t color,
    const ANM_DRAW *const draw)
{
    Gfx_Flush();
    const GFX_COLOR rgba = M_Unpack(color);
    const GFX_VERTEX vertices[4] = {
        { { min.x, min.y, 0 }, rgba, {} },
        { { max.x, min.y, 0 }, rgba, {} },
        { { max.x, max.y, 0 }, rgba, {} },
        { { min.x, max.y, 0 }, rgba, {} },
    };
    m_State.destination = GFX_BLEND_FACTOR_INVERSE_SOURCE_ALPHA;
    m_State.world_sprite = nullptr;
    const GFX_STATE state = {
        .blend = GFX_BLEND_CUSTOM,
        .source_factor = m_State.source,
        .destination_factor = m_State.destination,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write && m_State.depth_write,
        .alpha_ref = ANM_ALPHA_REF,
    };
    const GFX_VIEW view = Anm_GetScreenView(draw->view.viewport, 0);
    Gfx_SetView(&view);
    Gfx_DrawQuad(&state, nullptr, vertices, 0);
}

void Anm_SetCamera(const ANM_CAMERA *const camera)
{
    m_State.camera = *camera;
    m_State.viewport_overridden = false;
}

void Anm_SetViewport(const VIEWPORT viewport)
{
    m_State.viewport = viewport;
    m_State.viewport_overridden = true;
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
        if (vm->rotation.z == 0.0f) {
            M_DrawUnrotated(vm, draw, true);
        } else {
            M_DrawRotated(vm, draw);
        }
        break;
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
    case ANM_DRAW_MODE_STRIP_ALT:
    case ANM_DRAW_MODE_ARC:
        M_DrawStrip(vm, draw);
        break;
    case ANM_DRAW_MODE_FAN:
        M_DrawFan(vm, draw);
        break;
    default:
        break;
    }
}

void Anm_DrawLayer(const int32_t layer, const ANM_DRAW *const draw)
{
    m_State.callback_draw = *draw;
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

void Anm_ResetDrawState(void)
{
    m_State.world_sprite = nullptr;
    Anm_ResetColorModulation();
}

void Anm_DrawRing(ANM_VM *const vm)
{
    m_State.depth_write = false;
    M_DrawRing(vm, &m_State.callback_draw);
}

void Anm_SetDepthWrite(const bool enabled)
{
    m_State.depth_write = enabled;
}
