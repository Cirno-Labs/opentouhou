#include "th08/playfield.h"

#include <string.h>

static PLAYFIELD m_Playfield;
const PLAYFIELD *const g_Playfield = &m_Playfield;

void Playfield_Reset(void)
{
    memset(&m_Playfield, 0, sizeof(m_Playfield));
    Playfield_ResetArea();
    m_Playfield.player_area = (PLAY_RECT) { 8.0f, 16.0f, 368.0f, 416.0f };
}

void Playfield_ResetArea(void)
{
    m_Playfield.area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
}

void Playfield_Update(void)
{
    m_Playfield.viewport = (VIEWPORT) {
        .x = (float)(uint32_t)m_Playfield.area.x,
        .y = (float)(uint32_t)m_Playfield.area.y,
        .width = (float)(uint32_t)m_Playfield.area.width,
        .height = (float)(uint32_t)m_Playfield.area.height,
        .min_z = 0.0f,
        .max_z = 1.0f,
    };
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

bool Playfield_IsInArea(
    const float x, const float y, const float width, const float height)
{
    // Negated comparisons keep a NaN coordinate inside, as in the original.
    return !(x + width / 2.0f < 0.0f) && !(x - width / 2.0f > 384.0f)
        && !(y + height / 2.0f < 0.0f) && !(y - height / 2.0f > 448.0f);
}

ANM_DRAW Playfield_GetDraw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(m_Playfield.viewport, ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    return draw;
}
