#include "th10/playfield.h"

static const PLAYFIELD m_Playfield = {
    .area = { -192.0f, 0.0f, 384.0f, 448.0f },
    .player_area = { -184.0f, 32.0f, 368.0f, 400.0f },
    .viewport = { 32.0f, 16.0f, 384.0f, 448.0f, 0.0f, 1.0f },
};

const PLAYFIELD *const g_Playfield = &m_Playfield;

// Where play-area 0, 0 lands on the screen. Both differences are exact,
// so adding them matches the original's single addition of 224 and 16.
static VEC2 M_Origin(void)
{
    return (VEC2) {
        m_Playfield.viewport.x - m_Playfield.area.x,
        m_Playfield.viewport.y - m_Playfield.area.y,
    };
}

VEC3 Playfield_ToScreen(const VEC3 pos)
{
    const VEC2 origin = M_Origin();
    return (VEC3) { pos.x + origin.x, pos.y + origin.y, pos.z };
}

VEC3 Playfield_FromScreen(const VEC3 pos)
{
    const VEC2 origin = M_Origin();
    return (VEC3) { pos.x - origin.x, pos.y - origin.y, pos.z };
}
