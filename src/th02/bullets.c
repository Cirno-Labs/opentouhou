#include "th02/bullets.h"

#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bullets_private.h"
#include "th02/display/draw.h"
#include "th02/effects.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/random.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

// A pattern's spawn direction, as its bullet index resolves.
typedef struct {
    int16_t speed;
    int16_t next_index;
    uint8_t angle;
    bool aimed;
    bool last;
} BULLET_DIRECTION;

typedef struct {
    int8_t rank;
    int8_t speed_bias;
    uint8_t base_layers;
    uint8_t layers;
    uint8_t slow_cycle;
} BULLET_SPAWN;

static BULLETS m_Bullets;
const BULLETS *const g_Bullets = &m_Bullets;
BULLETS *const p_Bullets = &m_Bullets;

static BULLET_SPAWN m_Spawn;

static int M_FanOffset(const int count, const int width, const int16_t index)
{
    int offset = width * (count == 2 ? 3 : count == 3 ? 8 : 6);
    if (count == 2) {
        if (index == 0) {
            offset += 3;
        } else if (index == 1) {
            offset = -3 - offset;
        }
    } else if (count == 3) {
        if (index == 0) {
            offset = 0;
        } else if (index == 1) {
            offset += 8;
        } else if (index == 2) {
            offset = -8 - offset;
        }
    } else if (count == 4) {
        if (index == 0) {
            offset += 3;
        } else if (index == 1) {
            offset = -3 - offset;
        } else if (index == 2) {
            offset = 9 + offset * 3;
        } else if (index == 3) {
            offset = -9 - offset * 3;
        }
    } else {
        if (index == 0) {
            offset = 0;
        } else if (index == 1) {
            offset += 6;
        } else if (index == 2) {
            offset = -6 - offset;
        } else if (index == 3) {
            offset = 12 + offset * 2;
        } else if (index == 4) {
            offset = -12 - offset * 2;
        }
    }
    return offset;
}

// Clears the spawn state, once per MAIN process.
static void M_ClearSpawn(void)
{
    memset(&m_Spawn, 0, sizeof(m_Spawn));
}

// Sets the speed bias for rank: -10 on Easy, +12 on Lunatic, else zero.
static void M_InitSpawn(const int8_t rank)
{
    m_Spawn.rank = rank;
    m_Spawn.speed_bias = rank == 0 ? -10 : rank == 3 ? 12 : 0;
    m_Spawn.base_layers = rank == 2 || rank == 3 ? 1 : 0;
    m_Spawn.layers = m_Spawn.base_layers;
}

// Reports whether a spawn is outside X=24..416, Y=0..383, inclusive.
static bool M_Outside(const int16_t left, const int16_t top)
{
    return left < 24 || left > 416 || top < 0 || top > 383;
}

// Tunes speed by performance and rank; returns true to skip the spawn, as
// Easy does every other slow bullet. Other slow speeds clamp to 16.
static bool M_Tune(int16_t *const speed)
{
    const int16_t product = Math16_Wrap((int32_t)*speed * g_Performance->value);
    *speed = Math16_Wrap((int32_t)*speed + product / 48 + m_Spawn.speed_bias);
    if (*speed >= 16) {
        return false;
    }
    m_Spawn.slow_cycle++;
    if (m_Spawn.rank == 0 && (m_Spawn.slow_cycle & 1) != 0) {
        return true;
    }
    *speed = 16;
    return false;
}

// Reports whether to skip a spawn that is outside, during a bomb or
// rejected by tuning; gravity bullets skip tuning.
static bool M_Skip(
    const int16_t left, const int16_t top, const bool gravity,
    int16_t *const speed)
{
    return M_Outside(left, top) || g_Bomb->active != 0
        || (!gravity && M_Tune(speed));
}

// Replaces layers with base_layers*multiplier modulo 256.
static void M_Layers(const uint8_t multiplier)
{
    m_Spawn.layers = (uint8_t)(m_Spawn.base_layers * multiplier);
}

// Steps to the next layer at half speed, +8 on Lunatic; returns false at
// the last layer, or below speed 16, which keeps the lowered speed.
static bool M_NextLayer(
    int16_t *const layer, int16_t *const index, int16_t *const speed)
{
    if (*layer >= m_Spawn.layers) {
        return false;
    }
    *speed = *speed / 2 - (*speed < 0 && *speed % 2 != 0);
    if (m_Spawn.rank == 3) {
        *speed += 8;
    }
    if (*speed < 16) {
        return false;
    }
    (*layer)++;
    *index = 0;
    return true;
}

// Returns bullet index's direction in a pattern, drawing random angle then
// speed and wrapping as retail does, even past the fan tables.
static BULLET_DIRECTION M_Direction(
    const int16_t pattern, const int16_t index, const uint8_t angle,
    const int16_t speed)
{
    BULLET_DIRECTION result = { .speed = speed,
                                .next_index = Math16_Wrap((int32_t)index + 1),
                                .angle = angle,
                                .aimed = true };
    int offset = 0;
    if (pattern >= BULLET_FAN2 && pattern <= BULLET_FAN5_WIDE_AIMED) {
        const int code = pattern - 1;
        const int count = code / 6 + 2;
        offset = M_FanOffset(count, (code % 6) % 3, index);
        result.last = index == count - 1;
        result.aimed = code % 6 >= 3;
    } else {
        switch (pattern) {
        case BULLET_FAN2_EXTRA_WIDE_AIMED:
            offset = index == 0 ? 14 : index == 1 ? -14 : 11;
            result.last = index == 1;
            break;
        case BULLET_AIMED:
            result.last = true;
            break;
        case BULLET_SINGLE:
            result.aimed = false;
            result.last = true;
            break;
        case BULLET_RING2:
            offset = index == 0 ? 0 : 128;
            result.aimed = false;
            result.last = index != 0;
            break;
        case BULLET_RING4:
        case BULLET_RING8:
        case BULLET_RING16:
        case BULLET_RING32: {
            const int count = pattern == BULLET_RING4 ? 4
                : pattern == BULLET_RING8             ? 8
                : pattern == BULLET_RING16            ? 16
                                                      : 32;
            offset = index * (256 / count);
            result.aimed = false;
            result.last = index >= count - 1;
            break;
        }
        case BULLET_MIRROR:
            offset = index == 0 ? 0 : 128 - angle * 2;
            result.aimed = false;
            result.last = index != 0;
            break;
        case BULLET_RANDOM_ONE:
        case BULLET_RANDOM:
        case BULLET_RANDOM_SPEED:
            offset = Random_RingU8();
            result.aimed = false;
            result.last = pattern == BULLET_RANDOM_ONE || index >= angle;
            if (pattern == BULLET_RANDOM_SPEED) {
                result.speed =
                    Math16_Wrap((int32_t)speed + Random_RingU8And(31));
            }
            break;
        default:
            break;
        }
    }
    result.angle = (uint8_t)(angle + offset);
    return result;
}

static void M_Chase(
    BULLET *const bullet, const MATH16_VECTOR from, const MATH16_VECTOR target,
    const int16_t speed)
{
    bullet->velocity.x = Math16_Wrap(
        (int32_t)bullet->velocity.x
        + (from.x < target.x       ? speed
               : from.x > target.x ? -speed
                                   : 0));
    bullet->velocity.y = Math16_Wrap(
        (int32_t)bullet->velocity.y
        + (from.y < target.y       ? speed
               : from.y > target.y ? -speed
                                   : 0));
}

static void M_Special(
    BULLET *const bullet, const uint8_t back, const uint32_t frame)
{
    const MATH16_VECTOR from = {
        Math16_ToPixel(bullet->position[back].x),
        Math16_ToPixel(bullet->position[back].y),
    };
    const MATH16_VECTOR target = {
        Math16_Wrap((int32_t)g_Player->current.x + 8),
        Math16_Wrap((int32_t)g_Player->current.y + 8),
    };
    MATH16_VECTOR velocity;
    switch (bullet->motion) {
    case BULLET_MOTION_CHASE:
        M_Chase(bullet, from, target, m_Bullets.motion_a);
        break;
    case BULLET_MOTION_HOMING:
        bullet->phase++;
        if (bullet->phase < m_Bullets.motion_b) {
            velocity = Math16_Aim(from, target, bullet->speed, 0);
            bullet->velocity = (ENTITY_POINT) { velocity.x, velocity.y };
        } else {
            bullet->motion = 0;
        }
        break;
    case BULLET_MOTION_SLOW_THEN_AIM:
        if ((frame & 7) != 0) {
            break;
        }
        bullet->velocity.x /= 2;
        bullet->velocity.y /= 2;
        if (bullet->velocity.x == 0 && bullet->velocity.y == 0) {
            velocity = Math16_Aim(from, target, bullet->speed, 0);
            bullet->velocity = (ENTITY_POINT) { velocity.x, velocity.y };
            bullet->phase++;
            if (bullet->phase >= m_Bullets.turn_limit) {
                bullet->motion = 0;
            }
        }
        break;
    case BULLET_MOTION_GRAVITY:
        bullet->velocity.y =
            Math16_Wrap((int32_t)bullet->velocity.y + m_Bullets.motion_a);
        break;
    case BULLET_MOTION_DRIFT:
    case BULLET_MOTION_DRIFT_CHASE:
        bullet->angle = (uint8_t)(bullet->angle + m_Bullets.motion_a);
        if (bullet->motion == BULLET_MOTION_DRIFT) {
            bullet->speed = (uint8_t)(bullet->speed + m_Bullets.motion_b);
        }
        velocity = Math16_Vector(bullet->speed, bullet->angle);
        bullet->velocity = (ENTITY_POINT) { velocity.x, velocity.y };
        if (bullet->motion == BULLET_MOTION_DRIFT_CHASE) {
            M_Chase(bullet, from, target, m_Bullets.motion_b);
        }
        bullet->phase++;
        if (bullet->phase > m_Bullets.turn_limit) {
            bullet->motion = 0;
        }
        break;
    case BULLET_MOTION_BOUNCE:
    case BULLET_MOTION_BOUNCE_VERTICAL:
        if (bullet->motion == BULLET_MOTION_BOUNCE
            && (from.x < 40 || from.x > 392)) {
            bullet->velocity.x = Math16_Wrap(-(int32_t)bullet->velocity.x);
            bullet->phase++;
        }
        if (from.y < 24 || from.y > 360) {
            bullet->velocity.y = Math16_Wrap(-(int32_t)bullet->velocity.y);
            bullet->phase++;
        }
        if (bullet->phase > m_Bullets.turn_limit) {
            bullet->motion = 0;
        }
        break;
    default:
        break;
    }
}

static void M_DrawPellet(
    const BULLET_IMAGES *const images, const int16_t left, const int16_t top)
{
    const uint16_t scaled = (uint16_t)((uint16_t)top << 6);
    uint16_t offset = (uint16_t)(left / 8 + scaled + (scaled >> 2));
    for (size_t row = 0; row < 8; row++) {
        const uint16_t bits = images->rows[(uint16_t)left & 7][row];
        Draw_MaskByte(offset, (uint8_t)bits, 15);
        Draw_MaskByte((uint32_t)offset + 1, (uint8_t)(bits >> 8), 15);
        offset = (uint16_t)(offset + 80);
        if ((int16_t)offset >= 32000) {
            offset -= 32000;
        }
    }
}

void Bullets_Init(void)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    M_ClearSpawn();
}

void Bullets_ResetStage(const int8_t rank, const bool reduce_effects)
{
    Effects_ResetSparksStage(reduce_effects);
    for (size_t i = 0; i < BULLET_COUNT; i++) {
        m_Bullets.slots[i].state = ENTITY_FREE;
    }
    m_Bullets.motion_a = 1;
    m_Bullets.motion_b = 64;
    m_Bullets.turn_limit = 1;
    M_InitSpawn(rank);
}

static void M_AddBullet(
    const uint8_t back, const int16_t left, const int16_t top,
    const uint8_t angle, const uint8_t pattern, const int16_t image,
    int16_t speed, const bool sprite)
{
    ASSERT(back < 2);
    if (M_Skip(left, top, sprite && pattern == BULLET_MOTION_GRAVITY, &speed)) {
        return;
    }
    size_t slot = 0;
    int16_t index = 0;
    int16_t layer = 0;
    do {
        while (slot < BULLET_COUNT) {
            BULLET *const bullet = &m_Bullets.slots[slot++];
            if (bullet->state != ENTITY_FREE) {
                continue;
            }
            bullet->state = ENTITY_ACTIVE;
            bullet->kind = sprite ? BULLET_SPRITE : BULLET_PELLET;
            bullet->motion = sprite ? pattern : 0;
            bullet->phase = 0;
            bullet->angle = angle;
            if (sprite) {
                bullet->sprite = (uint8_t)image;
                bullet->speed = (uint8_t)speed;
            }
            bool last = true;
            MATH16_VECTOR velocity;
            if (!sprite || pattern < BULLET_MOTION_CHASE) {
                const BULLET_DIRECTION direction =
                    M_Direction(pattern, index, angle, speed);
                index = direction.next_index;
                last = direction.last;
                if (direction.aimed) {
                    const MATH16_VECTOR target = {
                        Math16_Wrap((int32_t)g_Player->current.x + 12),
                        Math16_Wrap((int32_t)g_Player->current.y + 20),
                    };
                    velocity = Math16_Aim(
                        (MATH16_VECTOR) { left, top }, target, direction.speed,
                        direction.angle);
                } else {
                    velocity = Math16_Vector(direction.speed, direction.angle);
                }
            } else {
                velocity = Math16_Vector(speed, angle);
            }
            bullet->position[back] = (ENTITY_POINT) { Math16_FromPixel(left),
                                                      Math16_FromPixel(top) };
            bullet->velocity = (ENTITY_POINT) { velocity.x, velocity.y };
            if (last) {
                break;
            }
        }
    } while (M_NextLayer(&layer, &index, &speed));
}

void Bullets_AddPellets(
    const uint8_t back, const int16_t left, const int16_t top,
    const uint8_t angle, const uint8_t pattern, const int16_t speed)
{
    M_AddBullet(back, left, top, angle, pattern, 0, speed, false);
}

void Bullets_AddSprites(
    const uint8_t back, const int16_t left, const int16_t top,
    const uint8_t angle, const uint8_t motion, const int16_t image,
    const int16_t speed)
{
    M_AddBullet(back, left, top, angle, motion, image, speed, true);
}

void Bullets_Invalidate(const PLAYFIELD_PAGES pages)
{
    ASSERT(pages.back < 2 && pages.front < 2);
    for (size_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->state == ENTITY_FREE) {
            continue;
        }
        const int16_t size = bullet->kind * 8;
        Background_Mark(
            pages.scroll, Math16_ToPixel(bullet->position[pages.back].x),
            Math16_ToPixel(bullet->position[pages.back].y), size, size);
        if (bullet->state == ENTITY_REMOVE) {
            bullet->state = ENTITY_FREE;
        } else {
            bullet->position[pages.back] = bullet->position[pages.front];
        }
    }
}

void Bullets_RemoveAll(const PLAYFIELD_PAGES pages)
{
    Bullets_Invalidate(pages);
    for (size_t i = 0; i < BULLET_COUNT; i++) {
        if (m_Bullets.slots[i].state == ENTITY_ACTIVE) {
            m_Bullets.slots[i].state = ENTITY_REMOVE;
        }
    }
}

void Bullets_Update(
    const PLAYFIELD_PAGES pages, const uint32_t frame,
    const PATTERN_BANK *const patterns, const BULLET_IMAGES *const images)
{
    ASSERT(pages.back < 2 && g_Video.drawing_page == pages.back);
    bool charging = false;
    for (size_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.slots[i];
        if (bullet->state != ENTITY_ACTIVE) {
            continue;
        }
        ENTITY_POINT *const position = &bullet->position[pages.back];
        position->x = Math16_Wrap((int32_t)position->x + bullet->velocity.x);
        position->y = Math16_Wrap((int32_t)position->y + bullet->velocity.y);
        if (bullet->kind == BULLET_SPRITE) {
            M_Special(bullet, pages.back, frame);
        }
        const int16_t left = Math16_ToPixel(position->x);
        int16_t top = Math16_ToPixel(position->y);
        if (left <= 20 || left >= 416 || top >= 384 || top <= 0) {
            bullet->state = ENTITY_REMOVE;
            continue;
        }
        const bool pellet = bullet->kind == BULLET_PELLET;
        const int16_t minimum_x =
            Math16_Wrap((int32_t)g_Player->current.x + (pellet ? 7 : -3));
        const int16_t maximum_x =
            Math16_Wrap((int32_t)g_Player->current.x + (pellet ? 17 : 19));
        const int16_t minimum_y =
            Math16_Wrap((int32_t)g_Player->current.y + (pellet ? 12 : 4));
        const int16_t maximum_y =
            Math16_Wrap((int32_t)g_Player->current.y + (pellet ? 22 : 24));
        if (left >= minimum_x && left < maximum_x && top >= minimum_y
            && top <= maximum_y) {
            Player_Hit();
            bullet->state = ENTITY_REMOVE;
            continue;
        }
        top = Math16_Wrap((int32_t)top + pages.scroll);
        if (top >= 400) {
            top -= 400;
        }
        if (pellet) {
            if (!charging) {
                Draw_ChargerSetColor(15);
                charging = true;
            }
            M_DrawPellet(images, left, top);
        } else {
            Draw_ChargerOff();
            const PATTERN *const pattern = &patterns->entries[bullet->sprite];
            ASSERT(pattern->data != nullptr);
            Draw_SpriteRollTiny(pattern, left, top);
            charging = false;
        }
    }
    Draw_ChargerOff();
}

void Bullets_SetMotion(const int16_t motion_a, const int16_t motion_b)
{
    m_Bullets.motion_a = motion_a;
    m_Bullets.motion_b = motion_b;
}

void Bullets_SetTurnLimit(const int16_t turn_limit)
{
    m_Bullets.turn_limit = turn_limit;
}

void Bullets_SetSpawnLayers(const uint8_t multiplier)
{
    M_Layers(multiplier);
}
