#include "th095/anm/draw.h"

#include "th095/anm/lists.h"
#include "th095/anm/texture.h"
#include "th095/anm/vm.h"

#include "core/base/color.h"
#include "core/math/x87.h"
#include "stg/sse.h"

#include <math.h>

typedef struct {
    ANM_CAMERA camera;
    float fade_near;
    float fade_far;
    uint32_t fade_color;
    VEC3 fade_eye;
    bool modulate;
    uint32_t modulate_color;
    uint8_t blend_mode; // the ANM_BLEND of the VM drawn last
    GFX_BLEND blend; // the blend set last
    // The texture coordinates that ANM_DRAW_MODE_WORLD set last, kept for
    // the next VM of the same sprite without a u scroll.
    const ANM_SPRITE *world_sprite;
    VEC2 world_uv0;
    VEC2 world_uv1;
} M_STATE;

static M_STATE m_State = {
    .modulate_color = COLOR_ARGB(0x80, 0x80, 0x80, 0x80),
    .blend_mode = ANM_BLEND_ALPHA,
    .blend = GFX_BLEND_ALPHA,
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

// Sets the blend of vm's mode when it differs from the mode drawn last;
// world picks ANM_BLEND_ADD_WORLD's blend too.
static GFX_BLEND M_Blend(const ANM_VM *const vm, const bool world)
{
    if (vm->blend_mode == m_State.blend_mode) {
        return m_State.blend;
    }
    m_State.blend_mode = vm->blend_mode;
    if (vm->blend_mode == ANM_BLEND_ALPHA) {
        m_State.blend = GFX_BLEND_ALPHA;
    } else if (
        vm->blend_mode == ANM_BLEND_ADD
        || (world && vm->blend_mode == ANM_BLEND_ADD_WORLD)) {
        m_State.blend = GFX_BLEND_ADD;
    }
    return m_State.blend;
}

static bool M_Visible(const ANM_VM *const vm)
{
    return vm->shown && vm->visible && (vm->color >> 24) != 0
        && vm->sprite_data != nullptr && vm->sprite_data->texture >= 0
        && Anm_GetTexture(vm->sprite_data->texture) != nullptr;
}

static GFX_STATE M_State(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    return (GFX_STATE) {
        .blend = M_Blend(vm, false),
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write,
        .alpha_ref = ANM_ALPHA_REF,
        .repeat = true,
        .filter = GFX_FILTER_LINEAR,
    };
}

static void M_Record(
    const ANM_VM *const vm, const ANM_DRAW *const draw, const VEC3 positions[4],
    const GFX_COLOR colors[4], const VEC2 uv0, const VEC2 uv1)
{
    const GFX_VERTEX vertices[4] = {
        { positions[0], colors[0], { uv0.x, uv0.y } },
        { positions[1], colors[1], { uv1.x, uv0.y } },
        { positions[3], colors[3], { uv1.x, uv1.y } },
        { positions[2], colors[2], { uv0.x, uv1.y } },
    };
    const GFX_STATE state = M_State(vm, draw);
    Gfx_SetView(&draw->view);
    Gfx_DrawQuad(&state, Anm_GetTexture(vm->sprite_data->texture), vertices, 0);
}

// Moves the quad by the camera's origin, rounds it to pixel edges if round
// is set, and draws it unless it lies outside the viewport, in colors or
// else vm's color.
static void M_Submit(
    const ANM_VM *const vm, const ANM_DRAW *const draw, VEC3 positions[4],
    const bool round, const GFX_COLOR *const colors)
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
    if (max_x < viewport->x || max_y < viewport->y
        || min_x > viewport->x + viewport->width
        || min_y > viewport->y + viewport->height) {
        return;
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
    M_Record(vm, draw, positions, colors != nullptr ? colors : own, uv0, uv1);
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

// Places the corners of a w by h quad, anchored as vm, turned by sine and
// cosine about center, at the depth z.
static void M_Corners(
    const ANM_VM *const vm, VEC3 positions[4], const float w, const float h,
    const float sine, const float cosine, const VEC2 center, const float z)
{
    const float x0 = M_AnchorStart(vm->anchor_x, w);
    const float y0 = M_AnchorStart(vm->anchor_y, h);
    const float xs[4] = { x0, x0 + w, x0, x0 + w };
    const float ys[4] = { y0, y0, y0 + h, y0 + h };
    for (int32_t i = 0; i < 4; i++) {
        positions[i] = (VEC3) {
            xs[i] * cosine - ys[i] * sine + center.x,
            xs[i] * sine + ys[i] * cosine + center.y,
            z,
        };
    }
}

static void M_DrawUnrotated(
    const ANM_VM *const vm, const ANM_DRAW *const draw, const bool round)
{
    const float w = vm->sprite_width * vm->scale_x;
    const float h = vm->sprite_height * vm->scale_y;
    const VEC3 at = Vec3_Add(vm->pos, vm->pos_offset);
    float x0 = at.x + M_AnchorStart(vm->anchor_x, w);
    float y0 = at.y + M_AnchorStart(vm->anchor_y, h);
    if (round && vm->anchor_x == ANM_ANCHOR_CENTER) {
        x0 = floorf(x0);
    }
    if (round && vm->anchor_y == ANM_ANCHOR_CENTER) {
        y0 = floorf(y0);
    }
    VEC3 positions[4] = {
        { x0, y0, at.z },
        { x0 + w, y0, at.z },
        { x0, y0 + h, at.z },
        { x0 + w, y0 + h, at.z },
    };
    M_Submit(vm, draw, positions, round, nullptr);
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
    const VEC2 center = {
        vm->pos.x + vm->pos_offset.x,
        vm->pos.y + vm->pos_offset.y,
    };
    VEC3 positions[4];
    // The original leaves pos_offset's depth out here alone.
    M_Corners(vm, positions, w, h, sine, cosine, center, vm->pos.z);
    M_Submit(vm, draw, positions, false, nullptr);
}

static VEC3 M_Project(const VEC3 v, const MAT4 *const world)
{
    const GFX_VIEW *const view = &m_State.camera.view;
    return Sse_Vec3Project(
        v, &view->viewport, &view->projection, &view->view, world);
}

static bool M_ProjectCenter(const ANM_VM *const vm, VEC3 positions[4])
{
    const VEC3 at = Vec3_Add(vm->pos, vm->pos_offset);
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
    const float w = half * vm->sprite_width * vm->scale_x;
    const float h = half * vm->sprite_height * vm->scale_y;
    float sine = 0.0f;
    float cosine = 0.0f;
    X87_SinCos(vm->rotation.z, &sine, &cosine);
    const VEC2 xy = { center.x, center.y };
    M_Corners(vm, positions, w, h, sine, cosine, xy, vm->pos.z);
    return true;
}

static MAT4 M_Rotation(const int32_t axis, const float angle)
{
    MAT4 rotation = Mat4_Identity();
    float sine = 0.0f;
    float cosine = 0.0f;
    if (axis == 2) {
        X87_SinCos(angle, &sine, &cosine);
    } else {
        Sse_SinCos(angle, &sine, &cosine);
    }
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

static MAT4 M_ProjectQuad(ANM_VM *const vm, VEC3 positions[4])
{
    M_RefreshDrawMatrix(vm);
    MAT4 world = vm->draw_matrix;
    world.m[3][0] += vm->pos_offset.x + vm->pos.x;
    world.m[3][1] += vm->pos_offset.y + vm->pos.y;
    world.m[3][2] = vm->pos.z;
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
    if (m_State.fade_near >= distance) {
        return 0.0f;
    }
    const float span = m_State.fade_near - m_State.fade_far;
    return (m_State.fade_near - distance) / span;
}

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
    const VEC3 at = Vec3_Add(vm->pos, vm->pos_offset);
    const float fade = M_Fade(Vec3_Length(Vec3_Sub(at, m_State.fade_eye)));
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
    M_Submit(vm, draw, positions, false, colors);
}

static void M_DrawProjected3DFaded(ANM_VM *const vm, const ANM_DRAW *const draw)
{
    VEC3 positions[4];
    const MAT4 world = M_ProjectQuad(vm, positions);
    const uint32_t color = M_RawColor(vm);
    GFX_COLOR colors[4];
    for (int32_t i = 0; i < 4; i++) {
        const VEC3 corner = Mat4_TransformCoord(m_Quad[i], &world);
        const VEC3 delta = Vec3_Sub(corner, m_State.fade_eye);
        const float fade = M_Fade(Vec3_Length(delta));
        uint32_t faded = color;
        if (fade >= 1.0f) {
            faded = (m_State.fade_color & 0x00ffffffu) | (color & 0xff000000u);
        } else if (fade > 0.0f) {
            faded = M_FadeRgb(color, fade);
        }
        colors[i] = M_Unpack(faded);
    }
    M_Submit(vm, draw, positions, false, colors);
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
    const VEC3 at = Vec3_Add(vm->pos, vm->pos_offset);
    const float half_w = fabsf(vm->sprite_width * vm->scale_x * 0.5f);
    const float half_h = fabsf(vm->sprite_height * vm->scale_y * 0.5f);
    MAT4 world = vm->draw_matrix;
    world.m[3][0] = at.x + M_WorldShift(vm->anchor_x, half_w);
    world.m[3][1] = at.y + M_WorldShift(vm->anchor_y, half_h);
    world.m[3][2] = at.z;
    // The original tests the u scroll twice and never the v scroll.
    if (m_State.world_sprite != vm->sprite_data || vm->uv_scroll_x != 0.0f) {
        m_State.world_sprite = vm->sprite_data;
        m_State.world_uv0 = (VEC2) {
            vm->sprite_data->u0 + vm->uv_scroll_x,
            vm->sprite_data->v0 + vm->uv_scroll_y,
        };
        m_State.world_uv1 = (VEC2) {
            vm->size_matrix.m[0][0] + m_State.world_uv0.x,
            vm->size_matrix.m[1][1] + m_State.world_uv0.y,
        };
    }
    const VEC2 uv0 = m_State.world_uv0;
    const VEC2 uv1 = m_State.world_uv1;
    const GFX_VERTEX vertices[4] = {
        { m_Quad[0], {}, { uv0.x, uv0.y } },
        { m_Quad[1], {}, { uv1.x, uv0.y } },
        { m_Quad[3], {}, { uv1.x, uv1.y } },
        { m_Quad[2], {}, { uv0.x, uv1.y } },
    };
    GFX_VERTEX colored[4];
    const GFX_COLOR color = M_Unpack(M_Modulate(M_RawColor(vm)));
    for (int32_t i = 0; i < 4; i++) {
        colored[i] = vertices[i];
        colored[i].color = color;
    }
    const GFX_STATE state = {
        .blend = M_Blend(vm, true),
        .color_op = GFX_COLOR_MODULATE,
        .depth_test = draw->depth_test,
        .depth_write = draw->depth_write,
        .alpha_ref = ANM_ALPHA_REF,
        .factor_color = true,
        .repeat = true,
        .filter = GFX_FILTER_LINEAR,
    };
    GFX_VIEW view = GfxView_OffsetPixels(&m_State.camera.view, 0.5f, 0.5f);
    view.id = ANM_VIEW_WORLD;
    const GFX_OBJECT object = { .world = &world };
    Gfx_SetView(&view);
    Gfx_DrawObject(
        &state, Anm_GetTexture(vm->sprite_data->texture), colored, &object);
}

// Draws count vertices from the first as a strip or, with fan set, a fan
// around the first, two triangles to a quad.
static void M_DrawVertices(
    const ANM_VM *const vm, const ANM_DRAW *const draw,
    const ANM_VERTEX *const vertices, const int32_t count, const bool fan)
{
    GFX_STATE state = M_State(vm, draw);
    state.depth_write = state.depth_write && !fan;
    GFX_TEXTURE *const texture = Anm_GetTexture(vm->sprite_data->texture);
    Gfx_SetView(&draw->view);
    const int32_t first = fan ? 1 : 0;
    for (int32_t i = first; i + (fan ? 1 : 3) < count; i += 2) {
        int32_t corners[4];
        if (fan) {
            const int32_t last = i + 2 < count ? i + 2 : i + 1;
            corners[0] = i;
            corners[1] = 0;
            corners[2] = last;
            corners[3] = i + 1;
        } else {
            for (int32_t c = 0; c < 4; c++) {
                corners[c] = i + m_StripCorners[c];
            }
        }
        GFX_VERTEX quad[4];
        for (int32_t c = 0; c < 4; c++) {
            const ANM_VERTEX *const from = &vertices[corners[c]];
            quad[c] = (GFX_VERTEX) {
                from->pos,
                M_Unpack(from->color),
                { from->u, from->v },
            };
        }
        Gfx_DrawQuad(&state, texture, quad, 0);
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

void Anm_SetFadeEye(const VEC3 eye)
{
    m_State.fade_eye = eye;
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

void Anm_ResetDrawState(void)
{
    m_State.blend_mode = ANM_BLEND_KEEP;
    m_State.blend = GFX_BLEND_ALPHA;
    m_State.world_sprite = nullptr;
}

void Anm_DrawRect(const GFX_RECT rect, const uint32_t color)
{
    const float x0 = (float)rect.x;
    const float y0 = (float)rect.y;
    const float x1 = (float)(rect.x + rect.width);
    const float y1 = (float)(rect.y + rect.height);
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
    Anm_ResetDrawState();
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
    case ANM_DRAW_MODE_ROTATED_ALT:
        M_DrawRotated(vm, draw);
        break;
    case ANM_DRAW_MODE_PROJECTED:
        if (M_ProjectCenter(vm, positions)) {
            M_Submit(vm, draw, positions, false, nullptr);
        }
        break;
    case ANM_DRAW_MODE_PROJECTED_3D:
        M_ProjectQuad(vm, positions);
        M_Submit(vm, draw, positions, false, nullptr);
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
        if (vm->strip != nullptr) {
            M_DrawVertices(vm, draw, vm->strip, vm->int_vars[0] * 2, false);
        }
        break;
    case ANM_DRAW_MODE_RING:
        if (vm->ring != nullptr) {
            M_DrawVertices(
                vm, draw, vm->ring->vertices, ANM_RING_SPOKES + 2, true);
        }
        break;
    default:
        break;
    }
}

void Anm_DrawLayer(const int32_t layer, const ANM_DRAW *const draw)
{
    for (ANM_VM *vm = Anm_GetLayer(layer); vm != nullptr;
         vm = vm->next_in_layer) {
        if (!vm->removing) {
            Anm_DrawSprite(vm, draw);
        }
    }
}
