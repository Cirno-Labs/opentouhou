#include "th04/lasers.h"

#include "th04/audio.h"
#include "th04/display/draw.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

typedef enum {
    LASER_FREE,
    LASER_LINE,
    LASER_GROW,
    LASER_STATIC,
    LASER_SHRINK,
} LASER_FLAG;

typedef struct {
    uint8_t flag;
    uint8_t unused1;
    MATH16_VECTOR origin;
    uint8_t unused2[4];
    int16_t frame;
    int16_t line_frames;
    int16_t static_frames;
    uint8_t color;
    uint8_t unused3;
    int16_t maximum_radius;
    int16_t radius;
    int16_t radius_speed;
} LASER;

typedef struct {
    LASER template;
    LASER slots[2];
    bool active;
} LASERS;

static const CLIP m_Clip = { 32, 16, 415, 383 };
static LASERS m_Lasers;

static void M_Box(
    int16_t left, int16_t top, int16_t right, int16_t bottom,
    const uint8_t color)
{
    if (left > right) {
        const int16_t saved = left;
        left = right;
        right = saved;
    }
    if (top > bottom) {
        const int16_t saved = top;
        top = bottom;
        bottom = saved;
    }
    Draw_BoxFill(&m_Clip, left, top, right, bottom, color);
}

static void M_Band(
    const MATH16_VECTOR center, const int16_t left, const int16_t right,
    const int16_t width, const int16_t radius, const uint8_t color)
{
    Draw_CircleFill(center, (uint16_t)radius, color);
    M_Box(left, center.y, Math16_Wrap(left + width), 383, color);
    M_Box(Math16_Wrap(right - width), center.y, right, 383, color);
}

void Lasers_Begin(void)
{
    memset(&m_Lasers, 0, sizeof(m_Lasers));
    m_Lasers.active = true;
    Lasers_ResetStage();
}

void Lasers_End(void)
{
    memset(&m_Lasers, 0, sizeof(m_Lasers));
}

void Lasers_ResetStage(void)
{
    ASSERT(m_Lasers.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_Lasers.slots); i++) {
        m_Lasers.slots[i].flag = LASER_FREE;
    }
    m_Lasers.template.frame = 0;
    m_Lasers.template.flag = LASER_LINE;
    m_Lasers.template.radius = 1;
    m_Lasers.template.radius_speed = 1;
}

void Lasers_SetTemplate(const LASER_TEMPLATE *const value)
{
    ASSERT(
        m_Lasers.active && value->maximum_radius >= 0
        && value->radius_speed > 0);
    m_Lasers.template.origin = value->origin;
    m_Lasers.template.color = value->color;
    m_Lasers.template.maximum_radius = value->maximum_radius;
    m_Lasers.template.radius_speed = value->radius_speed;
    m_Lasers.template.line_frames = value->line_frames;
    m_Lasers.template.static_frames = value->static_frames;
}

void Lasers_Add(void)
{
    ASSERT(m_Lasers.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_Lasers.slots); i++) {
        LASER *const laser = &m_Lasers.slots[i];
        if (laser->flag == LASER_FREE) {
            *laser = m_Lasers.template;
            Audio_PlayEffect(5);
            return;
        }
    }
}

bool Lasers_Update(const MATH16_VECTOR player)
{
    ASSERT(m_Lasers.active);
    bool hit = false;
    for (size_t i = 0; i < ARRAY_SIZE(m_Lasers.slots); i++) {
        LASER *const laser = &m_Lasers.slots[i];
        if (laser->flag == LASER_FREE) {
            continue;
        }
        if (laser->flag == LASER_LINE) {
            if (laser->frame >= laser->line_frames) {
                laser->flag++;
                laser->frame = 0;
                Audio_PlayEffect(6);
            }
        } else if (laser->flag == LASER_GROW) {
            laser->radius = Math16_Wrap(laser->radius + laser->radius_speed);
            if (laser->radius >= laser->maximum_radius) {
                laser->flag++;
                laser->frame = 0;
                laser->radius = laser->maximum_radius;
            }
        } else if (laser->flag == LASER_STATIC) {
            if (laser->frame >= laser->static_frames) {
                laser->flag++;
                laser->frame = 0;
            }
        } else if (laser->flag == LASER_SHRINK) {
            laser->radius = Math16_Wrap(laser->radius - laser->radius_speed);
            if (laser->radius <= 1) {
                laser->flag = LASER_FREE;
            }
        }
        laser->frame = Math16_Wrap(laser->frame + 1);
        if (laser->flag <= LASER_LINE) {
            continue;
        }
        if (Math16_Wrap(laser->origin.y + Math16_Wrap(laser->radius * 8))
            > player.y) {
            continue;
        }
        int16_t radius = Math16_Wrap(laser->radius * 4);
        if (radius >= 256) {
            radius = 256;
        }
        radius = Math16_Wrap(laser->radius * 16 - radius);
        if (Math16_Wrap(laser->origin.x - radius) <= player.x
            && Math16_Wrap(laser->origin.x + radius) >= player.x) {
            hit = true;
        }
    }
    return hit;
}

void Lasers_Draw(void)
{
    ASSERT(m_Lasers.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_Lasers.slots); i++) {
        const LASER *const laser = &m_Lasers.slots[i];
        if (laser->flag == LASER_FREE) {
            continue;
        }
        const int16_t x = Math16_Wrap(Math16_ToPixel(laser->origin.x) + 32);
        if (laser->flag == LASER_LINE) {
            const MATH16_VECTOR from = {
                x,
                Math16_Wrap(Math16_ToPixel(laser->origin.y) + 16),
            };
            const MATH16_VECTOR to = { x, 383 };
            Draw_Line(&m_Clip, from, to, 15);
            continue;
        }
        const MATH16_VECTOR center = {
            x,
            Math16_Wrap(Math16_ToPixel(laser->origin.y) + laser->radius + 16),
        };
        const int16_t left = Math16_Wrap(x - laser->radius);
        const int16_t right = Math16_Wrap(x + laser->radius);
        const int16_t quarter = MIN(laser->radius / 4, 16);
        if (quarter / 2 != 0) {
            M_Band(
                center, left, right, quarter / 2, laser->radius, laser->color);
        }
        if (quarter != 0) {
            M_Band(
                center, Math16_Wrap(left + quarter / 2),
                Math16_Wrap(right - quarter / 2), quarter - quarter / 2,
                Math16_Wrap(laser->radius - quarter / 2),
                (uint8_t)(laser->color + 1));
        }
        Draw_CircleFill(
            center, (uint16_t)Math16_Wrap(laser->radius - quarter), 15);
        M_Box(
            Math16_Wrap(left + quarter), center.y, Math16_Wrap(right - quarter),
            383, 15);
    }
}
