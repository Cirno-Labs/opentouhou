#include "th01/line_bullet.h"

static void M_HitTest(const int16_t right, const int16_t bottom)
{
    if (right > g_Player->left && right < g_Player->left + 32 && bottom > 384
        && !g_Player->invincible) {
        Player_Hit();
    }
}

void LineBullet_PutAndHitTest(
    const int16_t left, const int16_t top, const int16_t right,
    const int16_t bottom, const uint8_t color)
{
    Video_Line(left, top, right, bottom, color);
    M_HitTest(right, bottom);
}

void LineBullet_PutPatternedAndHitTest(
    const int16_t left, const int16_t top, const int16_t right,
    const int16_t bottom, const uint8_t color, const uint16_t pattern)
{
    Video_LinePatterned(left, top, right, bottom, color, pattern);
    M_HitTest(right, bottom);
}

void LineBullet_Erase(
    const int16_t left, const int16_t top, const int16_t right,
    const int16_t bottom)
{
    Video_LineErase(left, top, right, bottom);
}
