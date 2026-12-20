#include "th09/playfield.h"

static const PLAYFIELD m_Start = {
    .area = { -144.0f, 0.0f, 288.0f, 448.0f },
    .player_area = { -136.0f, 16.0f, 272.0f, 416.0f },
    .viewports = {
        [SIDE_P1] = { 16.0f, 16.0f, 288.0f, 448.0f, 0.0f, 1.0f },
        [SIDE_P2] = { 336.0f, 16.0f, 288.0f, 448.0f, 0.0f, 1.0f },
        [SIDE_SHARED] = { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f },
    },
    .camera = SIDE_SHARED,
};

static PLAYFIELD m_Playfield;
const PLAYFIELD *const g_Playfield = &m_Playfield;

void Playfield_Reset(void)
{
    m_Playfield = m_Start;
}

void Playfield_SetShake(const SIDE_ID side, const VEC2 shake)
{
    m_Playfield.shakes[side] = shake;
}

void Playfield_SetCamera(const SIDE_ID side)
{
    m_Playfield.camera = side;
}

bool Playfield_IsInArea(
    const float x, const float y, const float width, const float height)
{
    // Negated comparisons keep a NaN coordinate inside, as in the original.
    return !(x + width / 2.0f < -144.0f) && !(x - width / 2.0f > 144.0f)
        && !(y + height / 2.0f < 0.0f) && !(y - height / 2.0f > 448.0f);
}

VEC3 Playfield_ToScreen(const SIDE_ID side, const VEC3 pos)
{
    const VIEWPORT *const viewport = &m_Playfield.viewports[side];
    return (VEC3) {
        viewport->x + pos.x - m_Playfield.area.x,
        viewport->y + pos.y - m_Playfield.area.y,
        pos.z,
    };
}

VEC3 Playfield_FromScreen(const SIDE_ID side, const VEC3 pos)
{
    const VIEWPORT *const viewport = &m_Playfield.viewports[side];
    return (VEC3) {
        pos.x - viewport->x + m_Playfield.area.x,
        pos.y - viewport->y + m_Playfield.area.y,
        pos.z,
    };
}

ANM_DRAW Playfield_GetDraw(const SIDE_ID side)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    const uint32_t id = (uint32_t)ANM_VIEW_PLAY_AREA + (uint32_t)side;
    draw.view = Anm_GetScreenView(m_Playfield.viewports[side], id);
    draw.interpolate = true;
    draw.shake = m_Playfield.shakes[side];
    return draw;
}
