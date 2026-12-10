#include "th05/laser_pool.h"

#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/performance.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

#define M_DISTANCE_MIN 256
#define M_DISTANCE_MAX 8800
#define M_SHOOT_OUT_WIDTH 6
#define M_DECAY_WIDTH_MAX 28
#define M_HIT_BOX 192
#define M_HIT_STEP 256

static const CLIP m_Stage = { 32, 16, 415, 383 };

static LASER_POOL m_Lasers;
static bool m_Active;

const LASER_POOL *const g_LaserPool = &m_Lasers;

static LASER *M_Slot(const uint8_t slot)
{
    ASSERT(m_Active && slot < LASER_COUNT);
    return &m_Lasers.slots[slot];
}

static MATH16_VECTOR M_Polar(
    const MATH16_VECTOR center, const int16_t length, const int32_t angle)
{
    return (MATH16_VECTOR) {
        Math16_PolarX(center.x, length, angle),
        Math16_PolarY(center.y, length, angle),
    };
}

static MATH16_VECTOR M_Screen(const MATH16_VECTOR point)
{
    return (MATH16_VECTOR) {
        Math16_Wrap(Math16_ToPixel(point.x) + 32),
        Math16_Wrap(Math16_ToPixel(point.y) + 16),
    };
}

static void M_AddFixed(
    const uint8_t slot, const int16_t active_age, const int16_t shrink_age)
{
    LASER *const laser = M_Slot(slot);
    if (laser->state != LASER_FREE) {
        return;
    }
    const LASER_TEMPLATE *const value = &m_Lasers.template;
    laser->state = LASER_WAIT_TO_GROW;
    laser->origin = value->origin;
    laser->start = M_DISTANCE_MIN;
    laser->end = M_DISTANCE_MAX;
    laser->age = 0;
    laser->active_age = active_age;
    laser->shrink_age = shrink_age;
    laser->color = value->color;
    laser->grow_width = value->width;
    laser->width = 1;
    laser->angle = value->angle;
    Audio_PlayEffect(AUDIO_EFFECT_LASER);
}

static void M_ShootOut(LASER *const laser)
{
    if (laser->start < M_DISTANCE_MAX) {
        laser->end = Math16_Wrap(laser->end + laser->speed);
    }
    if (laser->age >= laser->active_age) {
        laser->start = Math16_Wrap(laser->start + laser->speed);
    }
}

// Steps 12 by 12 pixel boxes from the end of the ray to its start, 16
// pixels apart, comparing unsigned 16-bit offsets as the original does.
static bool M_Hits(const LASER *const laser, const MATH16_VECTOR player)
{
    int16_t distance = laser->end;
    do {
        const MATH16_VECTOR box =
            M_Polar(laser->origin, distance, laser->angle);
        const uint16_t y = (uint16_t)(box.y + M_HIT_BOX / 2 - player.y);
        const uint16_t x = (uint16_t)(box.x + M_HIT_BOX / 2 - player.x);
        if (y < M_HIT_BOX && x < M_HIT_BOX) {
            return true;
        }
        distance = Math16_Wrap(distance - M_HIT_STEP);
    } while (distance >= laser->start);
    return false;
}

// Builds the ray's four corners in screen pixels, offsetting the start and
// end on the counterclockwise edge by the span between both edges, and
// fills what of it is on the playfield. Returns whether nothing is.
static bool M_Ray(const LASER *const laser, const uint8_t color)
{
    const int16_t half = (int16_t)(laser->width << 3);
    const MATH16_VECTOR origin = {
        Math16_Wrap(laser->origin.x + 32 * 16),
        Math16_Wrap(laser->origin.y + 16 * 16),
    };
    const MATH16_VECTOR clockwise =
        M_Polar(origin, half, (uint8_t)(laser->angle + 0x40));
    const MATH16_VECTOR counterclockwise =
        M_Polar(origin, half, (uint8_t)(laser->angle - 0x40));
    const MATH16_VECTOR span = {
        Math16_Wrap(clockwise.x - counterclockwise.x),
        Math16_Wrap(clockwise.y - counterclockwise.y),
    };
    const MATH16_VECTOR start =
        M_Polar(counterclockwise, laser->start, laser->angle);
    const MATH16_VECTOR end =
        M_Polar(counterclockwise, laser->end, laser->angle);
    MATH16_VECTOR corners[8] = {
        { Math16_ToPixel(start.x), Math16_ToPixel(start.y) },
        {
            Math16_ToPixel(Math16_Wrap(start.x + span.x)),
            Math16_ToPixel(Math16_Wrap(start.y + span.y)),
        },
        {
            Math16_ToPixel(Math16_Wrap(end.x + span.x)),
            Math16_ToPixel(Math16_Wrap(end.y + span.y)),
        },
        { Math16_ToPixel(end.x), Math16_ToPixel(end.y) },
    };
    return !Draw_StagePolygon(corners, 4, color);
}

static void M_Line(
    const LASER *const laser, const MATH16_VECTOR from, const uint8_t color)
{
    const MATH16_VECTOR start = M_Polar(from, laser->start, laser->angle);
    const MATH16_VECTOR end = M_Polar(from, laser->end, laser->angle);
    Draw_Line(&m_Stage, M_Screen(start), M_Screen(end), color);
}

static void M_DrawDecay(const LASER *const laser)
{
    const int16_t radius = (uint8_t)(laser->width << 3);
    M_Line(laser, M_Polar(laser->origin, radius, laser->angle + 0x40), 15);
    M_Line(laser, M_Polar(laser->origin, radius, laser->angle - 0x40), 15);
}

static void M_Draw(LASER *const laser)
{
    const MATH16_VECTOR center =
        M_Screen(M_Polar(laser->origin, M_DISTANCE_MIN, laser->angle));
    const bool disc = laser->start <= M_DISTANCE_MIN;
    uint8_t radius = MAX(laser->width, 2);
    LASER ray = *laser;
    if (laser->width >= 3) {
        if (disc) {
            Draw_CircleFill(center, radius, laser->color);
            radius = (uint8_t)(radius - 2);
        }
        if (laser->end > 2 * 16) {
            ray.end = Math16_Wrap(laser->end - 2 * 16);
            M_Ray(&ray, laser->color);
            ray.end = laser->end;
        }
        ray.width = (uint8_t)(ray.width - (ray.width >= 5 ? 4 : 2));
    }
    if (disc) {
        Draw_CircleFill(center, radius, 15);
    }
    if (ray.width <= 1) {
        M_Line(&ray, laser->origin, 15);
    } else if (M_Ray(&ray, 15)) {
        laser->state = LASER_FREE;
    }
}

void LaserPool_Begin(void)
{
    ASSERT(!m_Active);
    memset(&m_Lasers, 0, sizeof(m_Lasers));
    m_Active = true;
}

void LaserPool_End(void)
{
    memset(&m_Lasers, 0, sizeof(m_Lasers));
    m_Active = false;
}

void LaserPool_ResetStage(void)
{
    ASSERT(m_Active);
    memset(m_Lasers.slots, 0, sizeof(m_Lasers.slots));
}

void LaserPool_SetTemplate(const LASER_TEMPLATE *const value)
{
    ASSERT(m_Active);
    m_Lasers.template = *value;
}

void LaserPool_Add(void)
{
    ASSERT(m_Active);
    const LASER_TEMPLATE *const value = &m_Lasers.template;
    const uint8_t speed = Performance_TuneSpeed(value->speed);
    for (size_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Lasers.slots[i];
        if (laser->state != LASER_FREE) {
            continue;
        }
        laser->state = LASER_SHOOT_OUT;
        laser->start = M_DISTANCE_MIN;
        laser->end = M_DISTANCE_MIN;
        laser->age = 0;
        laser->active_age = value->active_age;
        laser->color = value->color;
        laser->speed = speed;
        laser->grow_width = M_SHOOT_OUT_WIDTH;
        laser->width = M_SHOOT_OUT_WIDTH;
        laser->angle = value->angle;
        laser->origin =
            M_Polar(value->origin, M_DISTANCE_MIN / 2, value->angle);
        Audio_PlayEffect(AUDIO_EFFECT_LASER);
        return;
    }
}

void LaserPool_AddFixed(const uint8_t slot)
{
    ASSERT(m_Active);
    M_AddFixed(
        slot, m_Lasers.template.active_age, m_Lasers.template.shrink_age);
}

void LaserPool_AddManual(const uint8_t slot)
{
    M_AddFixed(slot, -1, -1);
}

void LaserPool_Grow(const uint8_t slot)
{
    LASER *const laser = M_Slot(slot);
    if (laser->state == LASER_WAIT_TO_GROW) {
        laser->state = LASER_GROW;
        Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
    }
}

void LaserPool_Stop(const uint8_t slot)
{
    LASER *const laser = M_Slot(slot);
    if (laser->state == LASER_ACTIVE) {
        laser->state = LASER_SHRINK;
    } else if (laser->state == LASER_SHOOT_OUT) {
        laser->state = LASER_DECAY;
    } else if (laser->state != LASER_SHRINK && laser->state != LASER_DECAY) {
        laser->state = LASER_FREE;
    }
}

void LaserPool_SetOrigin(const uint8_t slot, const MATH16_VECTOR origin)
{
    M_Slot(slot)->origin = origin;
}

void LaserPool_SetAngle(const uint8_t slot, const uint8_t angle)
{
    M_Slot(slot)->angle = angle;
}

void LaserPool_Rewind(const uint8_t slot)
{
    M_Slot(slot)->state = LASER_SHRINK_AND_WAIT;
}

bool LaserPool_Update(const MATH16_VECTOR player, const bool clearing)
{
    ASSERT(m_Active);
    bool hit = false;
    for (size_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Lasers.slots[i];
        if (laser->state == LASER_FREE) {
            continue;
        }
        if (clearing && laser->state == LASER_SHOOT_OUT) {
            laser->state = LASER_DECAY;
            laser->speed /= 2;
        }
        switch (laser->state) {
        case LASER_SHOOT_OUT:
            M_ShootOut(laser);
            hit = M_Hits(laser, player) || hit;
            break;
        case LASER_WAIT_TO_GROW:
            if (laser->active_age > 0 && laser->age >= laser->active_age) {
                laser->state = LASER_GROW;
                Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
            }
            break;
        case LASER_GROW:
            if ((laser->age & 1) != 0) {
                laser->width = (uint8_t)(laser->width + 2);
            }
            if (laser->width >= laser->grow_width) {
                laser->state = LASER_ACTIVE;
            }
            break;
        case LASER_ACTIVE:
            hit = M_Hits(laser, player) || hit;
            if (laser->shrink_age > 0 && laser->age >= laser->shrink_age) {
                laser->state = LASER_SHRINK;
            }
            break;
        case LASER_SHRINK:
            if ((laser->age & 1) != 0) {
                laser->width = (uint8_t)(laser->width - 2);
            }
            if ((int8_t)laser->width < 1) {
                laser->state = LASER_FREE;
            }
            break;
        case LASER_SHRINK_AND_WAIT:
            if ((laser->age & 1) != 0) {
                laser->width = (uint8_t)(laser->width - 2);
            }
            if ((int8_t)laser->width <= 1) {
                laser->state = LASER_WAIT_TO_GROW;
                laser->age = 0;
            }
            break;
        case LASER_DECAY:
            M_ShootOut(laser);
            laser->width = (uint8_t)(laser->width + 2);
            if (laser->width >= M_DECAY_WIDTH_MAX) {
                laser->state = LASER_FREE;
            }
            break;
        default:
            break;
        }
        laser->age = Math16_Wrap(laser->age + 1);
    }
    return hit;
}

void LaserPool_Draw(void)
{
    ASSERT(m_Active);
    for (size_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Lasers.slots[i];
        if (laser->state == LASER_DECAY) {
            M_DrawDecay(laser);
        } else if (laser->state != LASER_FREE) {
            M_Draw(laser);
        }
    }
}
