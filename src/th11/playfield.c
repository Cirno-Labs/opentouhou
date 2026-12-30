#include "th11/playfield.h"

static const PLAYFIELD m_Playfield = {
    .area = { -192.0f, 0.0f, 384.0f, 448.0f },
    .player_area = { -184.0f, 32.0f, 368.0f, 400.0f },
    .viewport = { 32.0f, 16.0f, 384.0f, 448.0f, 0.0f, 1.0f },
};

const PLAYFIELD *const g_Playfield = &m_Playfield;

VEC3 Playfield_ToScreen(const VEC3 pos)
{
    return (VEC3) {
        (float)(pos.x + (double)m_Playfield.viewport.x - m_Playfield.area.x),
        (float)(pos.y + (double)m_Playfield.viewport.y - m_Playfield.area.y),
        pos.z,
    };
}

VEC3 Playfield_FromScreen(const VEC3 pos)
{
    return (VEC3) {
        (float)(pos.x - (double)m_Playfield.viewport.x + m_Playfield.area.x),
        (float)(pos.y - (double)m_Playfield.viewport.y + m_Playfield.area.y),
        pos.z,
    };
}
