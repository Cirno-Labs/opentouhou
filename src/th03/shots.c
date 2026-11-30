#include "th03/shots.h"

#include "th03/display/draw.h"
#include "th03/effects.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR top_left;
    int16_t velocity_y;
    uint8_t player;
    uint8_t cel;
    bool alive;
} SHOT;

static SHOT m_Shots[32];

void Shots_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
}

void Shots_BeginRound(void)
{
    for (size_t i = 0; i < 32; i++) {
        m_Shots[i].alive = false;
    }
}

void Shots_Add(const uint8_t player, const MATH16_VECTOR center, uint8_t pairs)
{
    ASSERT(player < 2 && (pairs == 1 || pairs == 2 || pairs == 4));
    int16_t left = Math16_Wrap(center.x - pairs * 256);
    for (; left <= -512; left = Math16_Wrap(left + 512)) {
        pairs--;
    }
    for (size_t i = 0; i < 32; i++) {
        SHOT *const shot = &m_Shots[i];
        if (shot->alive) {
            continue;
        }
        shot->alive = true;
        shot->top_left = (MATH16_VECTOR) { left, center.y };
        shot->velocity_y = -192;
        shot->player = player;
        shot->cel = 0;
        if (--pairs == 0) {
            break;
        }
        left = Math16_Wrap(left + 512);
        if (left >= 4608) {
            break;
        }
    }
}

void Shots_Update(void)
{
    for (size_t i = 0; i < 32; i++) {
        SHOT *const shot = &m_Shots[i];
        if (shot->alive) {
            shot->top_left.y = Math16_Wrap(shot->top_left.y + shot->velocity_y);
            if (shot->top_left.y <= -16) {
                shot->alive = false;
            }
        }
    }
}

void Shots_Draw(
    const PI_IMAGE *const pictures[2], const int16_t foreground_shift[2])
{
    for (size_t i = 0; i < 32; i++) {
        SHOT *const shot = &m_Shots[i];
        if (!shot->alive) {
            continue;
        }
        const PI_IMAGE *const picture = pictures[shot->player];
        ASSERT(picture->width == 320 && picture->height == 16);
        const SPRITE_VIEW sprite = {
            .pixels = picture->pixels + shot->cel * 16,
            .width = 16,
            .height = 8,
            .stride = 640,
        };
        const CLIP clip = { 0, 0, 639, 399 };
        const int16_t left = Math16_Wrap(
            16 + shot->player * 320 + Math16_ToPixel(shot->top_left.x)
            + foreground_shift[shot->player]);
        const int16_t top = Math16_ToPixel(shot->top_left.y) + 16;
        Draw_BattleSprite(&sprite, &clip, left, top, -1, DRAW_REPLACE, 0xffff);
        Draw_BattleSprite(
            &sprite, &clip, left + 16, top, -1, DRAW_REPLACE, 0xffff);
        shot->cel = (shot->cel + 1) % 4;
    }
}

uint8_t Shots_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const int16_t foreground_shift)
{
    ASSERT(player < 2);
    const MATH16_VECTOR top_left = { Math16_Wrap(center.x - radius.x),
                                     Math16_Wrap(center.y - radius.y) };
    const MATH16_VECTOR bottom_right = { Math16_Wrap(center.x + radius.x),
                                         Math16_Wrap(center.y + radius.y) };
    uint8_t damage = 0;
    for (size_t i = 0; i < 32; i++) {
        SHOT *const shot = &m_Shots[i];
        if (!shot->alive || shot->player != player) {
            continue;
        }
        const MATH16_VECTOR hit = {
            Math16_Wrap(shot->top_left.x + 256),
            Math16_Wrap(shot->top_left.y + 128),
        };
        if (Math16_Wrap(hit.x - 256) > bottom_right.x
            || Math16_Wrap(hit.x + 256) < top_left.x || hit.y < top_left.y
            || hit.y > bottom_right.y) {
            continue;
        }
        shot->alive = false;
        damage += 2;
        Effects_AddHit(player, hit, foreground_shift);
    }
    return damage;
}
