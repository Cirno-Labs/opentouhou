#include "th06/playfield.h"

#include "core/gfx/draw.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <string.h>

#define M_FOV MATH_PI_RATIO(1, 6)

static PLAYFIELD m_Playfield;
const PLAYFIELD *const g_Playfield = &m_Playfield;

static const PLAY_RECT m_Area = { 32.0f, 16.0f, 384.0f, 448.0f };

// Sets the camera matrices, shifted by offset unless it is null.
static void M_SetCamera(const VEC3 *const offset)
{
    const VIEWPORT *const viewport = &m_Playfield.viewport;
    const float mid_x = viewport->width / 2.0f;
    const float half_height = viewport->height / 2.0f;
    const float aspect = viewport->width / viewport->height;
    const float distance = half_height / X87_Tan(M_FOV / 2.0f);
    const VEC3 up = { 0.0f, 1.0f, 0.0f };
    const VEC3 at = offset != nullptr
        ? (VEC3) { mid_x + offset->x, -half_height + offset->y, 0.0f }
        : (VEC3) { mid_x, -half_height, 0.0f };
    const VEC3 from = {
        mid_x,
        -half_height,
        offset != nullptr ? -distance * offset->z : -distance,
    };
    m_Playfield.camera.view = Mat4_LookAtLH(from, at, up);
    m_Playfield.camera.projection =
        Mat4_PerspectiveFovLH(M_FOV, aspect, 100.0f, 10000.0f);
}

void Playfield_Reset(void)
{
    const GFX_FOG fog = m_Playfield.camera.fog;
    memset(&m_Playfield, 0, sizeof(m_Playfield));
    m_Playfield.camera.fog = fog;
    m_Playfield.area = m_Area;
    m_Playfield.player_area = (PLAY_RECT) { 8.0f, 16.0f, 368.0f, 416.0f };
}

void Playfield_ResetArea(void)
{
    m_Playfield.area = m_Area;
}

void Playfield_SetArea(const PLAY_RECT area)
{
    m_Playfield.area = area;
}

void Playfield_Update(void)
{
    m_Playfield.viewport = (VIEWPORT) {
        .x = (float)(uint32_t)m_Playfield.area.x,
        .y = (float)(uint32_t)m_Playfield.area.y,
        .width = (float)(uint32_t)m_Playfield.area.width,
        .height = (float)(uint32_t)m_Playfield.area.height,
        .min_z = 0.5f,
        .max_z = 1.0f,
    };
    M_SetCamera(&m_Playfield.camera.offset);
    // The original clears the depth only here, inside the viewport.
    GFX_VIEW view = GfxView_GetScreen();
    view.viewport = m_Playfield.viewport;
    Gfx_SetView(&view);
    Gfx_Clear(GFX_CLEAR_DEPTH, (GFX_COLOR) {});
}

void Playfield_SetViewport(const bool whole_screen)
{
    VIEWPORT *const viewport = &m_Playfield.viewport;
    const PLAY_RECT *const area = &m_Playfield.area;
    viewport->x = whole_screen ? 0.0f : (float)(uint32_t)area->x;
    viewport->y = whole_screen ? 0.0f : (float)(uint32_t)area->y;
    viewport->width = whole_screen ? 640.0f : (float)(uint32_t)area->width;
    viewport->height = whole_screen ? 480.0f : (float)(uint32_t)area->height;
}

void Playfield_SetCameraOffset(const VEC3 offset)
{
    m_Playfield.camera.offset = offset;
}

void Playfield_SetFixedCamera(void)
{
    m_Playfield.viewport.min_z = 0.0f;
    m_Playfield.viewport.max_z = 0.5f;
    M_SetCamera(nullptr);
}

void Playfield_SetFog(const GFX_FOG fog)
{
    m_Playfield.camera.fog = fog;
}

bool Playfield_IsInArea(
    const float x, const float y, const float width, const float height)
{
    const PLAY_RECT *const area = &m_Playfield.area;
    // Negated comparisons keep a NaN coordinate inside, as in the original.
    return !(x + width / 2.0f < 0.0f) && !(x - width / 2.0f > area->width)
        && !(y + height / 2.0f < 0.0f) && !(y - height / 2.0f > area->height);
}

ANM_DRAW Playfield_GetDraw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = (GFX_VIEW) {
        .view = m_Playfield.camera.view,
        .projection = m_Playfield.camera.projection,
        .viewport = m_Playfield.viewport,
        .fog = m_Playfield.camera.fog,
        .id = ANM_VIEW_CAMERA,
    };
    return draw;
}

ANM_DRAW Playfield_GetScreenDraw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(m_Playfield.viewport, ANM_VIEW_PLAY_AREA);
    return draw;
}
