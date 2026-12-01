#include "th03/charge.h"

#include "th03/display/draw.h"
#include "th03/effects.h"
#include "th03/session.h"
#include "th03/target.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR history[7];
    uint8_t state;
    uint8_t frame;
    uint8_t angle;
    uint8_t speed;
} REIMU_SHOT;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    bool active;
} MIMA_SHOT;

typedef struct {
    MATH16_VECTOR history[12];
    bool active;
    uint8_t frame;
} MARISA_SHOT;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    uint8_t state;
    uint8_t phase;
    uint8_t angle;
    uint8_t length;
} ELLEN_SHOT;

typedef struct {
    MATH16_VECTOR center;
    int16_t velocity_y;
    bool active;
} KOTOHIME_SHOT;

typedef struct {
    MATH16_VECTOR history[13];
    uint8_t angle;
    uint8_t length;
} KANA_SHOT;

typedef struct {
    MATH16_VECTOR center;
    uint8_t angle;
} RIKAKO_SHOT;

typedef struct {
    MATH16_VECTOR center;
    uint8_t age;
    uint8_t animation;
} CHIYURI_SHOT;

typedef struct {
    MATH16_VECTOR center;
    uint8_t state;
    uint8_t frame;
} YUMEMI_SHOT;

typedef struct {
    CLIP clip;
    uint8_t player;
    uint16_t frame;
    int16_t shift;
} CHARGE_DRAW;

typedef struct {
    REIMU_SHOT reimu[2][12];
    MIMA_SHOT mima[2][15];
    MARISA_SHOT marisa[2];
    ELLEN_SHOT ellen[2][32];
    KOTOHIME_SHOT kotohime[2];
    KANA_SHOT kana[2][4];
    RIKAKO_SHOT rikako[2][4];
    CHIYURI_SHOT chiyuri[2][8];
    YUMEMI_SHOT yumemi[2];
    MATH16_VECTOR rikako_center[2];
    int16_t rikako_radius[2];
    uint8_t mima_active[2];
    uint8_t mima_frame[2];
    uint8_t kana_active[2];
    uint8_t kana_frame[2];
    uint8_t rikako_active[2];
    uint8_t rikako_frame[2];
    uint8_t characters[2];
    bool reimu_alternate;
} CHARGE;

static CHARGE m_Charge;

static const uint8_t m_MimaShotAngles[6] = { 192, 182, 202, 192, 176, 208 };
static const uint8_t m_KanaShotAngles[4] = { 0x90, 0xb8, 0xc8, 0xf0 };

static const int16_t m_ReimuBeamColors[4] = { 2, 5, 6, -1 };

static const uint8_t m_MarisaBandStarts[3] = { 11, 6, 3 };
static const uint8_t m_MarisaBandEnds[3] = { 6, 3, 0 };
// clang-format off
static const uint8_t m_MarisaBandColors[3][2] = {
    { 9, 2 },
    { 10, 9 },
    { 10, 15 },
};
// clang-format on

static void M_Advance(MATH16_VECTOR *const center, const MATH16_VECTOR velocity)
{
    center->x = Math16_Wrap(center->x + velocity.x);
    center->y = Math16_Wrap(center->y + velocity.y);
}

static bool M_Outside(const MATH16_VECTOR center, const int16_t radius)
{
    return center.x <= -radius || center.x >= 4608 + radius
        || center.y <= -radius || center.y >= 5888 + radius;
}

static bool M_Overlap(
    const MATH16_VECTOR center, const MATH16_VECTOR left,
    const MATH16_VECTOR right, const int16_t margin)
{
    return Math16_Wrap(center.x - right.x) <= margin
        && Math16_Wrap(left.x - center.x) <= margin
        && Math16_Wrap(center.y - right.y) <= margin
        && Math16_Wrap(left.y - center.y) <= margin;
}

static void M_Circle(
    const uint8_t player, const MATH16_VECTOR left, const MATH16_VECTOR radius,
    RANDOM *const random, const int16_t shift)
{
    const uint16_t width = (uint16_t)(radius.x * 2);
    const uint16_t height = (uint16_t)(radius.y * 2);
    ASSERT(width != 0 && height != 0);
    const int16_t x = Math16_Wrap(left.x + Random_RingU16(random) % width);
    const int16_t y = Math16_Wrap(left.y + Random_RingU16(random) % height);
    Effects_AddHit(player, (MATH16_VECTOR) { x, y }, shift);
}

static SPRITE_VIEW M_View(
    const PI_IMAGE *const picture, const uint16_t x, const uint16_t y,
    const uint16_t width, const uint16_t height)
{
    ASSERT(picture->width == 320 && x + width <= 320);
    ASSERT(y + height * 2 <= picture->height);
    return (SPRITE_VIEW) {
        .pixels = picture->pixels + y * 320 + x,
        .width = width,
        .height = height,
        .stride = 640,
    };
}

static void M_Put(
    const CHARGE_DRAW *const draw, const SPRITE_VIEW sprite,
    const MATH16_VECTOR center, const int16_t x, const int16_t y,
    const int16_t color, const DRAW_BLEND blend)
{
    Draw_BattleSprite(
        &sprite, &draw->clip,
        Math16_Wrap(
            16 + draw->player * 320 + Math16_ToPixel(center.x) + draw->shift
            + x),
        Math16_Wrap(Math16_ToPixel(center.y) + y), color, blend, 0xffff);
}

static void M_Beam(
    const CHARGE_DRAW *const draw, const MATH16_VECTOR center,
    const uint8_t even, const uint8_t odd)
{
    const int16_t x = Math16_Wrap(
        16 + draw->player * 320 + Math16_ToPixel(center.x) + draw->shift);
    const int16_t bottom = center.y / 32 - (center.y % 32 < 0) + 8;
    const CLIP clip = { 0, 0, 639, 199 };
    for (int16_t column = x - 2; column <= x + 1; column++) {
        const uint8_t color = ((uint16_t)column & 1) != 0 ? odd : even;
        Draw_BoxFill(&clip, column, 8, column, bottom, color);
    }
}

static void M_YumemiRing(
    const CHARGE_DRAW *const draw, const SPRITE_VIEW sprite,
    const MATH16_VECTOR center, const int16_t radius, const uint8_t phase)
{
    for (uint8_t i = 0; i < 16; i++) {
        const uint8_t angle = (uint8_t)(draw->frame * 2 + i * 16);
        const MATH16_VECTOR position = {
            Math16_PolarX(Math16_Wrap(center.x - 256), radius, angle),
            Math16_PolarY(Math16_Wrap(center.y - 256), radius, angle + phase),
        };
        M_Put(draw, sprite, position, 0, 16, -1, DRAW_REPLACE);
    }
}

void Charge_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memset(&m_Charge, 0, sizeof(m_Charge));
    memcpy(m_Charge.characters, characters, sizeof(m_Charge.characters));
}

void Charge_BeginRound(void)
{
    for (uint8_t player = 0; player < 2; player++) {
        for (size_t i = 0; i < 12; i++) {
            m_Charge.reimu[player][i].state = 0;
        }
        for (size_t i = 0; i < 15; i++) {
            m_Charge.mima[player][i].active = false;
        }
        m_Charge.marisa[player].active = false;
        for (size_t i = 0; i < 32; i++) {
            m_Charge.ellen[player][i].state = 0;
        }
    }
}

CHARGE_RESULT Charge_Add(
    const uint8_t player, const MATH16_VECTOR center, RANDOM *const random)
{
    ASSERT(player < 2);
    CHARGE_RESULT result = { .sound = -1 };
    switch (m_Charge.characters[player]) {
    case CHARACTER_REIMU:
        for (uint8_t i = 0; i < 4; i++) {
            REIMU_SHOT *const shot = &m_Charge.reimu[player][i];
            shot->state = 1;
            shot->frame = 0;
            for (size_t j = 0; j < 7; j++) {
                shot->history[j] = center;
            }
            shot->angle = 0x90 + i * 0x20;
            shot->speed = 0x60;
        }
        m_Charge.reimu_alternate = true;
        break;
    case CHARACTER_MIMA: {
        m_Charge.mima_active[player] = 1;
        m_Charge.mima_frame[player] = 0;
        for (size_t i = 0; i < 15; i++) {
            MIMA_SHOT *const shot = &m_Charge.mima[player][i];
            shot->active = i == 0;
            shot->center = center;
            shot->velocity = Math16_Vector(176, m_MimaShotAngles[i % 6]);
        }
        break;
    }
    case CHARACTER_MARISA: {
        MARISA_SHOT *const shot = &m_Charge.marisa[player];
        shot->active = true;
        shot->frame = 0;
        for (size_t i = 0; i < 12; i++) {
            shot->history[i] =
                (MATH16_VECTOR) { center.x, Math16_Wrap(center.y - 256) };
        }
        result.stop_shooting = true;
        result.sound = 6;
        return result;
    }
    case CHARACTER_ELLEN:
        for (uint8_t i = 0; i < 32; i++) {
            ELLEN_SHOT *const shot = &m_Charge.ellen[player][i];
            shot->state = i * 2;
            shot->phase = 0;
            shot->center = center;
            shot->angle = (uint8_t)Random_RingU16(random);
            shot->length = 80;
        }
        break;
    case CHARACTER_KOTOHIME: {
        KOTOHIME_SHOT *const shot = &m_Charge.kotohime[player];
        shot->active = true;
        shot->center = center;
        shot->velocity_y = -16;
        result.sound = 6;
        return result;
    }
    case CHARACTER_KANA: {
        m_Charge.kana_active[player] = 1;
        m_Charge.kana_frame[player] = 0;
        for (size_t i = 0; i < 4; i++) {
            KANA_SHOT *const shot = &m_Charge.kana[player][i];
            for (size_t j = 0; j < 13; j++) {
                shot->history[j] = center;
            }
            shot->length = 48;
            shot->angle = m_KanaShotAngles[i];
        }
        break;
    }
    case CHARACTER_RIKAKO:
        m_Charge.rikako_active[player] = 1;
        m_Charge.rikako_frame[player] = 0;
        m_Charge.rikako_radius[player] = 128;
        m_Charge.rikako_center[player] = center;
        for (uint8_t i = 0; i < 4; i++) {
            m_Charge.rikako[player][i].center = center;
            m_Charge.rikako[player][i].angle = i * 64 + 32;
        }
        break;
    case CHARACTER_CHIYURI:
        m_Charge.chiyuri[player][0].animation = 0;
        m_Charge.chiyuri[player][0].center = center;
        result.stop_shooting = true;
        for (uint8_t i = 0; i < 8; i++) {
            m_Charge.chiyuri[player][i].age = i * 4 + 2;
        }
        break;
    case CHARACTER_YUMEMI: {
        YUMEMI_SHOT *const shot = &m_Charge.yumemi[player];
        shot->state = 1;
        shot->frame = 0;
        shot->center = center;
        break;
    }
    }
    return result;
}

CHARGE_RESULT Charge_AddHyper(
    const uint8_t player, const MATH16_VECTOR center, RANDOM *const random)
{
    ASSERT(player < 2);
    switch (m_Charge.characters[player]) {
    case CHARACTER_REIMU:
        for (size_t i = 0; i < 12; i++) {
            REIMU_SHOT *const shot = &m_Charge.reimu[player][i];
            if (shot->state != 0) {
                continue;
            }
            shot->state = 2;
            shot->frame = 0;
            for (size_t j = 0; j < 7; j++) {
                shot->history[j] = center;
            }
            shot->angle = 0xc0;
            shot->speed = 0xc0;
            break;
        }
        m_Charge.reimu_alternate = false;
        break;
    case CHARACTER_MARISA: {
        MARISA_SHOT *const shot = &m_Charge.marisa[player];
        CHARGE_RESULT result = { .sound = -1 };
        if (!shot->active) {
            result = Charge_Add(player, center, random);
        }
        shot->frame = 16;
        result.stop_shooting = true;
        return result;
    }
    case CHARACTER_ELLEN:
        for (size_t i = 0; i < 32; i++) {
            ELLEN_SHOT *const shot = &m_Charge.ellen[player][i];
            if (shot->state != 0) {
                continue;
            }
            shot->state = 1;
            shot->phase = 0;
            shot->center = center;
            shot->angle = (uint8_t)Random_RingU16(random);
            shot->length = 80;
            break;
        }
        break;
    case CHARACTER_RIKAKO:
        Charge_Add(player, center, random);
        m_Charge.rikako_active[player] = 2;
        break;
    default:
        LOG_FATAL(
            "No charge Hyper for character %u", m_Charge.characters[player]);
    }
    return (CHARGE_RESULT) { .sound = -1 };
}

void Charge_EndHyper(const uint8_t player)
{
    ASSERT(player < 2);
    if (m_Charge.characters[player] == CHARACTER_RIKAKO) {
        m_Charge.rikako_active[player] = 0;
    }
}

CHARGE_RESULT Charge_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    ASSERT(player < 2);
    CHARGE_RESULT result = { .sound = -1 };
    switch (m_Charge.characters[player]) {
    case CHARACTER_REIMU:
        for (uint8_t i = 0; i < 12; i++) {
            REIMU_SHOT *const shot = &m_Charge.reimu[player][i];
            if (shot->state == 0) {
                continue;
            }
            result.clear_charge = true;
            for (uint8_t j = 6; j > 0; j--) {
                shot->history[j] = shot->history[j - 1];
            }
            M_Advance(
                &shot->history[0], Math16_Vector(shot->speed, shot->angle));
            if (shot->state == 1) {
                if (shot->speed != 0) {
                    shot->speed -= 4;
                } else if (shot->frame >= 64) {
                    shot->state = 2;
                    shot->angle = i < 2 ? 0xb0 : 0xd0;
                    shot->speed = 0xe0;
                }
            }
            shot->frame++;
            if (M_Outside(shot->history[6], 384)) {
                shot->state = 0;
            }
        }
        break;
    case CHARACTER_MIMA: {
        if (m_Charge.mima_active[player] == 0) {
            break;
        }
        const uint8_t frame = ++m_Charge.mima_frame[player];
        for (uint8_t i = 0; i < 15; i++) {
            MIMA_SHOT *const shot = &m_Charge.mima[player][i];
            if (!shot->active) {
                continue;
            }
            M_Advance(&shot->center, shot->velocity);
            if (M_Outside(shot->center, 256)) {
                shot->active = false;
                if (i == 14) {
                    m_Charge.mima_active[player] = 0;
                }
            }
        }
        if (frame < 60 && frame % 4 == 0) {
            MIMA_SHOT *const shot = &m_Charge.mima[player][frame / 4];
            shot->active = true;
            shot->center = center;
            result.sound = 13;
        }
        result.clear_charge = true;
        break;
    }
    case CHARACTER_MARISA: {
        MARISA_SHOT *const shot = &m_Charge.marisa[player];
        if (!shot->active) {
            break;
        }
        result.clear_charge = true;
        shot->frame++;
        for (uint8_t i = 11; i > 0; i--) {
            shot->history[i] = shot->history[i - 1];
            shot->history[i].y = Math16_Wrap(shot->history[i].y + 24);
        }
        if (shot->frame < 24) {
            shot->history[0] =
                (MATH16_VECTOR) { center.x, Math16_Wrap(center.y - 256) };
        } else if (shot->frame > 36) {
            result.resume_shooting = true;
            shot->active = false;
        }
        break;
    }
    case CHARACTER_ELLEN: {
        bool active = false;
        for (size_t i = 0; i < 32; i++) {
            active |= m_Charge.ellen[player][i].state != 0;
        }
        if (!active) {
            break;
        }
        MATH16_VECTOR target = Target_Select(player, boss);
        target.y = Math16_Wrap(target.y - 1760);
        result.clear_charge = true;
        for (size_t i = 0; i < 32; i++) {
            ELLEN_SHOT *const shot = &m_Charge.ellen[player][i];
            if (shot->state == 0) {
                continue;
            }
            if (shot->state == 1) {
                M_Advance(&shot->center, shot->velocity);
                if (shot->phase == 0) {
                    shot->length -= 2;
                    shot->velocity = Math16_Vector(shot->length, shot->angle);
                    if (shot->length == 0) {
                        shot->phase = 1;
                        shot->angle = Math16_Angle(
                            Math16_Wrap(target.y - shot->center.y),
                            Math16_Wrap(target.x - shot->center.x));
                        shot->velocity = Math16_Vector(160, shot->angle);
                    }
                } else if (M_Outside(shot->center, 128)) {
                    shot->state = 0;
                }
            } else {
                if (--shot->state == 1) {
                    result.sound = 1;
                }
                shot->center = center;
            }
        }
        break;
    }
    case CHARACTER_KOTOHIME: {
        KOTOHIME_SHOT *const shot = &m_Charge.kotohime[player];
        if (!shot->active) {
            break;
        }
        result.clear_charge = true;
        shot->center.y = Math16_Wrap(shot->center.y + shot->velocity_y);
        if (shot->center.y <= -256) {
            shot->active = false;
            break;
        }
        shot->velocity_y = Math16_Wrap(shot->velocity_y - 2);
        break;
    }
    case CHARACTER_KANA: {
        const uint8_t state = m_Charge.kana_active[player];
        if (state == 0) {
            break;
        }
        result.clear_charge = true;
        for (size_t i = 0; i < 4; i++) {
            KANA_SHOT *const shot = &m_Charge.kana[player][i];
            const MATH16_VECTOR velocity =
                Math16_Vector(shot->length, shot->angle);
            for (uint8_t j = 12; j > 0; j--) {
                shot->history[j] = shot->history[j - 1];
            }
            M_Advance(&shot->history[0], velocity);
            if (state == 1) {
                shot->length--;
            }
        }
        if (state == 1) {
            m_Charge.kana[player][3].angle -= 2;
            m_Charge.kana[player][0].angle += 2;
            if (m_Charge.kana_frame[player] > 40) {
                m_Charge.kana_active[player] = 2;
                for (size_t i = 0; i < 4; i++) {
                    m_Charge.kana[player][i].length = 128;
                }
            }
        }
        if (m_Charge.kana[player][0].history[12].y <= -256) {
            m_Charge.kana_active[player] = 0;
        }
        m_Charge.kana_frame[player]++;
        break;
    }
    case CHARACTER_RIKAKO: {
        const uint8_t state = m_Charge.rikako_active[player];
        if (state == 0) {
            break;
        }
        result.clear_charge = true;
        const uint8_t frame = m_Charge.rikako_frame[player];
        MATH16_VECTOR *const field = &m_Charge.rikako_center[player];
        if (state == 1) {
            field->y = Math16_Wrap(field->y - 32);
        } else {
            *field = center;
        }
        int16_t radius = m_Charge.rikako_radius[player];
        for (uint8_t i = 0; i < 4; i++) {
            RIKAKO_SHOT *const shot = &m_Charge.rikako[player][i];
            shot->center = *field;
            M_Advance(&shot->center, Math16_Vector(radius, shot->angle));
            shot->angle += (i & 1) != 0 ? 8 : -8;
        }
        if (frame < 32) {
            radius = Math16_Wrap(radius + 32);
        } else if (state == 1) {
            if (frame > 128) {
                radius = Math16_Wrap(radius + 96);
                if (frame > 144) {
                    m_Charge.rikako_active[player] = 0;
                }
            }
        } else {
            m_Charge.rikako_frame[player] = 32;
        }
        m_Charge.rikako_radius[player] = radius;
        m_Charge.rikako_frame[player]++;
        break;
    }
    case CHARACTER_CHIYURI:
        if (m_Charge.chiyuri[player][7].age == 0) {
            break;
        }
        result.clear_charge = true;
        for (int16_t i = 7; i >= 0; i--) {
            CHIYURI_SHOT *const shot = &m_Charge.chiyuri[player][i];
            if (shot->age == 0) {
                return result;
            }
            if (shot->age != 1) {
                if (--shot->age == 1) {
                    shot->center = center;
                    result.sound = 15;
                }
            } else {
                shot->center.y = Math16_Wrap(shot->center.y - 224);
                if (shot->center.y < -768) {
                    if (i == 7) {
                        result.resume_shooting = true;
                    }
                    shot->age = 0;
                    continue;
                }
            }
            shot->animation++;
        }
        break;
    case CHARACTER_YUMEMI: {
        YUMEMI_SHOT *const shot = &m_Charge.yumemi[player];
        if (shot->state == 0) {
            break;
        }
        const uint8_t frame = ++shot->frame;
        if (shot->state == 1) {
            shot->center.y = Math16_Wrap(shot->center.y - 64);
            if (frame >= 64 || shot->center.y <= 0) {
                shot->state = 2;
                shot->frame = 0;
                result.sound = 7;
            }
        } else {
            if (frame >= 24 && frame % 2 == 0) {
                result.sound = 15;
            }
            if (frame >= 64) {
                shot->state = 0;
            }
        }
        result.clear_charge = true;
        break;
    }
    }
    return result;
}

CHARGE_HIT Charge_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const uint16_t result_frame,
    RANDOM *const random, const int16_t foreground_shift)
{
    ASSERT(player < 2);
    const MATH16_VECTOR left = { Math16_Wrap(center.x - radius.x),
                                 Math16_Wrap(center.y - radius.y) };
    const MATH16_VECTOR right = { Math16_Wrap(center.x + radius.x),
                                  Math16_Wrap(center.y + radius.y) };
    CHARGE_HIT hit = { .sound = -1 };
    switch (m_Charge.characters[player]) {
    case CHARACTER_REIMU:
        if (m_Charge.reimu_alternate && (result_frame & 1) != 0) {
            break;
        }
        for (size_t i = 0; i < 6; i++) {
            const REIMU_SHOT *const shot = &m_Charge.reimu[player][i];
            const MATH16_VECTOR p = shot->history[0];
            if (shot->state != 0 && p.x > -256 && p.x < 4608 && p.y > -256
                && M_Overlap(p, left, right, 320)) {
                M_Circle(player, left, radius, random, foreground_shift);
                hit.damage = 1;
                return hit;
            }
        }
        break;
    case CHARACTER_MIMA:
        if (m_Charge.mima_active[player] == 0) {
            break;
        }
        for (size_t i = 0; i < 15; i++) {
            const MIMA_SHOT *const shot = &m_Charge.mima[player][i];
            const MATH16_VECTOR p = shot->center;
            if (shot->active && Math16_Wrap(p.x - 256) <= right.x
                && Math16_Wrap(p.x + 256) >= left.x && p.y >= left.y
                && p.y <= right.y) {
                M_Circle(player, left, radius, random, foreground_shift);
                hit.damage++;
            }
        }
        break;
    case CHARACTER_MARISA: {
        const MARISA_SHOT *const shot = &m_Charge.marisa[player];
        if (!shot->active) {
            break;
        }
        for (size_t i = 0; i < 12; i += 4) {
            const MATH16_VECTOR p = shot->history[i];
            if (p.x >= left.x && p.x <= right.x && p.y >= left.y) {
                M_Circle(player, left, radius, random, foreground_shift);
                hit.damage = 1;
                return hit;
            }
        }
        break;
    }
    case CHARACTER_ELLEN:
        for (size_t i = 0; i < 32; i++) {
            ELLEN_SHOT *const shot = &m_Charge.ellen[player][i];
            const MATH16_VECTOR p = shot->center;
            if (shot->state == 1 && p.x >= left.x && p.x <= right.x
                && p.y >= left.y && p.y <= right.y) {
                M_Circle(player, left, radius, random, foreground_shift);
                shot->state = 0;
                hit.damage += 2;
            }
        }
        break;
    case CHARACTER_KOTOHIME: {
        const KOTOHIME_SHOT *const shot = &m_Charge.kotohime[player];
        const MATH16_VECTOR p = shot->center;
        if (shot->active && Math16_Wrap(p.x - right.x) <= 640
            && Math16_Wrap(left.x - p.x) <= 640 && p.y >= left.y
            && p.y <= right.y) {
            M_Circle(player, left, radius, random, foreground_shift);
            hit.damage = 3;
            hit.one_hit = true;
        }
        break;
    }
    case CHARACTER_KANA:
        if (m_Charge.kana_active[player] == 0) {
            break;
        }
        for (size_t i = 0; i < 4; i++) {
            for (size_t j = 0; j <= 12; j += 4) {
                if (M_Overlap(
                        m_Charge.kana[player][i].history[j], left, right,
                        192)) {
                    M_Circle(player, left, radius, random, foreground_shift);
                    hit.damage = 1;
                    return hit;
                }
            }
        }
        break;
    case CHARACTER_RIKAKO:
        if (m_Charge.rikako_active[player] == 0) {
            break;
        }
        for (size_t i = 0; i < 4; i++) {
            if (M_Overlap(
                    m_Charge.rikako[player][i].center, left, right, 192)) {
                M_Circle(player, left, radius, random, foreground_shift);
                hit.damage++;
            }
        }
        break;
    case CHARACTER_CHIYURI:
        for (int16_t i = 7; i >= 0; i--) {
            const CHIYURI_SHOT *const shot = &m_Charge.chiyuri[player][i];
            if (shot->age == 0) {
                break;
            }
            const MATH16_VECTOR p = shot->center;
            if (shot->age == 1 && Math16_Wrap(p.x - right.x) <= 224
                && Math16_Wrap(left.x - p.x) <= 224
                && Math16_Wrap(p.y - right.y) <= 512
                && Math16_Wrap(left.y - p.y) <= -256) {
                M_Circle(player, left, radius, random, foreground_shift);
                hit.damage++;
            }
        }
        break;
    case CHARACTER_YUMEMI: {
        YUMEMI_SHOT *const shot = &m_Charge.yumemi[player];
        if (shot->state == 0) {
            break;
        }
        if (shot->state == 1) {
            if (Math16_Wrap(shot->center.x - 128) <= right.x
                && Math16_Wrap(shot->center.x + 128) >= left.x
                && Math16_Wrap(shot->center.y - 128) <= right.y
                && Math16_Wrap(shot->center.y + 128) >= left.y) {
                shot->state = 2;
                shot->frame = 0;
                hit.sound = 7;
            }
        } else if (
            Math16_Wrap(shot->center.x - 896) <= right.x
            && Math16_Wrap(shot->center.x + 896) >= left.x
            && Math16_Wrap(shot->center.y - 896) <= right.y
            && Math16_Wrap(shot->center.y + 896) >= left.y) {
            M_Circle(player, left, radius, random, foreground_shift);
            hit.damage = 1;
        }
        break;
    }
    }
    return hit;
}

void Charge_Draw(
    const uint8_t player, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    ASSERT(player < 2);
    const CHARGE_DRAW draw = {
        .clip = { player * 320, 0, player * 320 + 319, 399 },
        .player = player,
        .frame = result_frame,
        .shift = foreground_shift,
    };
    switch (m_Charge.characters[player]) {
    case CHARACTER_REIMU:
        for (size_t i = 0; i < 12; i++) {
            const REIMU_SHOT *const shot = &m_Charge.reimu[player][i];
            if (shot->state == 0) {
                continue;
            }
            for (uint8_t pass = 0; pass < 4; pass++) {
                const uint8_t cel = (3 - pass + result_frame) & 3;
                M_Put(
                    &draw, M_View(extra, cel * 48, 96, 48, 24),
                    shot->history[6 - pass * 2], -24, -8,
                    m_ReimuBeamColors[pass], DRAW_REPLACE);
            }
        }
        break;
    case CHARACTER_MIMA:
        if (m_Charge.mima_active[player] == 0) {
            break;
        }
        for (size_t i = 0; i < 15; i++) {
            const MIMA_SHOT *const shot = &m_Charge.mima[player][i];
            if (shot->active) {
                M_Put(
                    &draw, M_View(normal, 128 + (i % 3) * 32, 0, 32, 8),
                    shot->center, -16, 8, -1, DRAW_REPLACE);
            }
        }
        break;
    case CHARACTER_MARISA: {
        const MARISA_SHOT *const shot = &m_Charge.marisa[player];
        if (!shot->active) {
            break;
        }
        for (uint8_t band = 0; band < 3; band++) {
            int16_t previous_x = 0;
            for (uint8_t i = m_MarisaBandStarts[band];
                 i > m_MarisaBandEnds[band]; i--) {
                const MATH16_VECTOR center = shot->history[i];
                const int16_t x = Math16_Wrap(
                    16 + player * 320 + Math16_ToPixel(center.x)
                    + foreground_shift);
                if (previous_x != x) {
                    M_Beam(
                        &draw, center, m_MarisaBandColors[band][0],
                        m_MarisaBandColors[band][1]);
                }
                previous_x = x;
            }
        }
        M_Beam(&draw, shot->history[0], 15, 15);
        break;
    }
    case CHARACTER_ELLEN:
        for (size_t i = 0; i < 32; i++) {
            const ELLEN_SHOT *const shot = &m_Charge.ellen[player][i];
            if (shot->state == 1) {
                const uint8_t cel = (uint8_t)(shot->angle + 16) >> 5;
                M_Put(
                    &draw, M_View(normal, 128 + cel * 16, 0, 16, 8),
                    shot->center, -8, 8, -1, DRAW_REPLACE);
            }
        }
        break;
    case CHARACTER_KOTOHIME: {
        const KOTOHIME_SHOT *const shot = &m_Charge.kotohime[player];
        if (shot->active) {
            M_Put(
                &draw, M_View(extra, 64, 96, 96, 16), shot->center, -48, 8, -1,
                DRAW_REPLACE);
        }
        break;
    }
    case CHARACTER_KANA:
        if (m_Charge.kana_active[player] == 0) {
            break;
        }
        for (size_t i = 0; i < 4; i++) {
            const KANA_SHOT *const shot = &m_Charge.kana[player][i];
            for (int16_t sample = 12; sample >= 0; sample -= 4) {
                M_Put(
                    &draw, M_View(extra, 0, sample * 8, 32, 16),
                    shot->history[sample], -16, 0, -1, DRAW_OR);
            }
        }
        break;
    case CHARACTER_RIKAKO:
        if (m_Charge.rikako_active[player] == 0) {
            break;
        }
        for (size_t i = 0; i < 4; i++) {
            M_Put(
                &draw, M_View(extra, 0, 0, 32, 16),
                m_Charge.rikako[player][i].center, -16, 0, -1, DRAW_REPLACE);
        }
        break;
    case CHARACTER_CHIYURI:
        for (int16_t i = 7; i >= 0; i--) {
            const CHIYURI_SHOT *const shot = &m_Charge.chiyuri[player][i];
            if (shot->age == 0) {
                break;
            }
            if (shot->age == 1) {
                M_Put(
                    &draw, M_View(extra, (shot->animation & 1) * 32, 0, 32, 24),
                    shot->center, -16, -8, -1, DRAW_REPLACE);
            }
        }
        break;
    case CHARACTER_YUMEMI: {
        const YUMEMI_SHOT *const shot = &m_Charge.yumemi[player];
        if (shot->state == 0) {
            break;
        }
        const uint8_t frame = shot->frame;
        const uint16_t x = (frame & 1) * 32;
        if (shot->state == 1) {
            M_Put(
                &draw, M_View(extra, x, 64, 32, 16), shot->center, -16, 0, -1,
                DRAW_REPLACE);
            break;
        }
        CHARGE_DRAW ring_draw = draw;
        ring_draw.frame = frame;
        const SPRITE_VIEW sprite = M_View(extra, x, 96, 32, 16);
        if (frame < 8) {
            M_YumemiRing(&ring_draw, sprite, shot->center, frame * 128, 0);
        } else if (frame < 16) {
            M_YumemiRing(
                &ring_draw, sprite, shot->center, (frame - 7) * 128, 32);
        } else if (frame < 24) {
            M_YumemiRing(
                &ring_draw, sprite, shot->center, (frame - 15) * 128, 224);
        } else if (frame < 32) {
            M_YumemiRing(
                &ring_draw, sprite, shot->center, (frame - 24) * 128, 0);
        } else if (frame < 40) {
            M_YumemiRing(
                &ring_draw, sprite, shot->center, (frame - 31) * 128, 32);
        } else if (frame < 48) {
            M_YumemiRing(
                &ring_draw, sprite, shot->center, (frame - 39) * 128, 224);
        } else if (frame < 64) {
            if (frame < 56) {
                M_YumemiRing(
                    &ring_draw, sprite, shot->center, (frame - 47) * 128, 32);
                M_YumemiRing(
                    &ring_draw, sprite, shot->center, (frame - 47) * 128, 224);
            }
            M_YumemiRing(
                &ring_draw, sprite, shot->center, (frame - 48) * 128, 0);
        }
        break;
    }
    }
}
