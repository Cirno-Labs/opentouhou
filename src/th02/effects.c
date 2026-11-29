#include "th02/effects.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"
#include "th02/random.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

#define SPARK_COUNT 64

typedef struct {
    uint8_t state;
    uint8_t age;
    ENTITY_POINT position[2];
    ENTITY_POINT velocity;
    uint8_t drawing;
    uint8_t reserved_1;
    uint8_t angle;
    uint8_t base_speed;
    uint8_t reserved_2;
    uint8_t preferred;
} SPARK;

typedef struct {
    SPARK slots[SPARK_COUNT];
    uint16_t next;
    int16_t acceleration_x;
    uint8_t sprite_interval;
    uint8_t age_limit;
} SPARKS;

#define WEATHER_PARTICLE_COUNT 50

typedef struct {
    ENTITY_STATE state;
    ENTITY_POINT position[2];
    int16_t speed;
} WEATHER_PARTICLE;

typedef struct {
    WEATHER_PARTICLE particles[WEATHER_PARTICLE_COUNT];
    int16_t storm_frame;
    uint16_t rain_frame;
    uint16_t lightning_frame;
    uint16_t lightning_next;
    uint16_t vortex_frame;
    bool rain_clip_reset;
    int16_t radius;
    int16_t center_x;
    int16_t center_y;
    uint8_t angle;
    ENTITY_POINT dots[2][64];
    uint16_t portal_top;
    uint8_t stage;
} WEATHER;

static SPARKS m_Sparks;

static void M_PutSpark(
    const SPARK_IMAGES *const images, const int16_t left, const uint16_t top,
    const uint8_t image)
{
    const uint16_t scaled = (uint16_t)(top << 6);
    uint16_t offset = (uint16_t)(left / 8 + scaled + (scaled >> 2));
    const uint32_t shift = (uint16_t)left & 7;
    for (size_t row = 0; row < 8; row++) {
        const uint16_t bits = images->rows[shift][image][row];
        Draw_MaskByte(offset, (uint8_t)bits, 14);
        Draw_MaskByte((uint32_t)offset + 1, (uint8_t)(bits >> 8), 14);
        offset = (uint16_t)(offset + 80);
        if ((int16_t)offset >= 32000) {
            offset -= 32000;
        }
    }
}

void Effects_InitSparks(void)
{
    memset(&m_Sparks, 0, sizeof(m_Sparks));
}

void Effects_ResetSparksStage(const bool reduce_effects)
{
    m_Sparks.sprite_interval = reduce_effects ? 7 : 1;
    m_Sparks.age_limit = reduce_effects ? 24 : 48;
    for (size_t i = 0; i < SPARK_COUNT; i++) {
        SPARK *const spark = &m_Sparks.slots[i];
        spark->state = ENTITY_FREE;
        spark->angle = (uint8_t)Random_U15();
        spark->base_speed = Random_U15() & 63;
        spark->preferred = (i & m_Sparks.sprite_interval) == 0 ? 14 : 0;
    }
}

void Effects_SetSparkDrift(const int16_t acceleration_x)
{
    m_Sparks.acceleration_x = acceleration_x;
}

void Effects_AddSparks(
    const uint8_t back, const int16_t left, uint16_t top, const int16_t speed,
    const int16_t count, const bool as_sprite)
{
    ASSERT(back < 2 && m_Sparks.next < SPARK_COUNT);
    if (top >= 400) {
        top -= 400;
    }
    const ENTITY_POINT position = { Math16_FromPixel(left),
                                    Math16_FromPixel((int16_t)top) };
    uint16_t slot = m_Sparks.next;
    for (int32_t i = 0; i < count; i++) {
        SPARK *const spark = &m_Sparks.slots[slot];
        spark->state = ENTITY_ACTIVE;
        spark->age = 0;
        spark->position[back] = position;
        spark->drawing = as_sprite ? 14 : spark->preferred;
        const int16_t length =
            as_sprite ? speed : Math16_Wrap(speed + spark->base_speed);
        const int32_t angle =
            as_sprite ? Math16_Wrap(i * 256) / count : spark->angle;
        const MATH16_VECTOR velocity = Math16_Vector(length, angle);
        spark->velocity = (ENTITY_POINT) { velocity.x, velocity.y };
        slot = (slot + 1) % SPARK_COUNT;
    }
    m_Sparks.next = (uint8_t)(m_Sparks.next + count) & (SPARK_COUNT - 1);
}

void Effects_InvalidateSparks(void)
{
    ASSERT(g_PlayfieldPages->back < 2 && g_PlayfieldPages->front < 2);
    for (size_t i = 0; i < SPARK_COUNT; i++) {
        SPARK *const spark = &m_Sparks.slots[i];
        if (spark->state == ENTITY_FREE) {
            continue;
        }
        const ENTITY_POINT position = spark->position[g_PlayfieldPages->back];
        const int16_t size = spark->drawing == 0 ? 1 : 8;
        Background_Mark(
            g_PlayfieldPages->scroll, Math16_ToPixel(position.x),
            Math16_ToPixel(position.y), size, size);
        if (spark->state == ENTITY_REMOVE) {
            spark->state = ENTITY_FREE;
        } else {
            spark->position[g_PlayfieldPages->front ^ 1] =
                spark->position[g_PlayfieldPages->front];
        }
    }
}

void Effects_UpdateSparks(const SPARK_IMAGES *const images)
{
    ASSERT(g_PlayfieldPages->back < 2);
    Draw_ChargerSetColor(14);
    for (size_t i = 0; i < SPARK_COUNT; i++) {
        SPARK *const spark = &m_Sparks.slots[i];
        if (spark->state != ENTITY_ACTIVE) {
            continue;
        }
        ENTITY_POINT *const position = &spark->position[g_PlayfieldPages->back];
        position->x = Math16_Wrap(position->x + spark->velocity.x);
        spark->velocity.x =
            Math16_Wrap(spark->velocity.x + m_Sparks.acceleration_x);
        position->y = Math16_Wrap(position->y + spark->velocity.y);
        const int16_t left = Math16_ToPixel(position->x);
        const int16_t top = Math16_ToPixel(position->y);
        spark->velocity.y = Math16_Wrap(spark->velocity.y + 1);
        spark->age++;
        if (left < 32 || left >= 408 || top <= 8 || top >= 384
            || spark->age > m_Sparks.age_limit) {
            spark->state = ENTITY_REMOVE;
            continue;
        }
        uint16_t rolled = (uint16_t)((int32_t)top + g_PlayfieldPages->scroll);
        if (rolled >= 400) {
            rolled -= 400;
        }
        if (spark->drawing == 0) {
            const int16_t y = Math16_Wrap(rolled);
            Draw_BoxFill(g_DrawClip, left, y, left, y);
        } else {
            M_PutSpark(images, left, rolled, spark->age & 7);
        }
    }
    Draw_ChargerOff();
}

static WEATHER m_Weather;

static void M_Lightning(void)
{
    if (m_Weather.lightning_frame == 0) {
        return;
    }
    if (m_Weather.lightning_frame == 1) {
        m_Weather.lightning_next = 100;
    }
    m_Weather.lightning_frame++;
    const uint16_t frame = m_Weather.lightning_frame;
    const uint16_t next = m_Weather.lightning_next;
    if (frame >= next && (uint16_t)(next + 8) > frame) {
        Palette_SetTone((frame & 1) != 0 ? 140 : 100);
        if ((uint16_t)(next + 7) == frame) {
            Palette_SetTone(100);
            m_Weather.lightning_next += (Random_RingU16() & 0x3ff) + 20;
        }
    }
}

static void M_Add(const int16_t left)
{
    for (size_t i = 0; i < WEATHER_PARTICLE_COUNT; i++) {
        WEATHER_PARTICLE *const p = &m_Weather.particles[i];
        if (p->state == ENTITY_FREE) {
            p->state = ENTITY_ACTIVE;
            p->position[0] = p->position[1] = (ENTITY_POINT) { left, 16 };
            p->speed = Random_RingU8And(3) + 3;
            return;
        }
    }
}

static void M_Dot(const int16_t left, const uint16_t top, const uint8_t color)
{
    const uint8_t shift = (uint16_t)left & 7;
    const uint16_t mask =
        (uint16_t)((0xc0u >> shift) | (0xc0u << (16 - shift)));
    const uint16_t scaled = (uint16_t)(top << 6);
    uint16_t offset = (uint16_t)(left / 8 + scaled + (scaled >> 2));
    for (unsigned row = 0; row < 2; row++) {
        for (unsigned lane = 0; lane < 2; lane++) {
            uint8_t *const pixels = g_Video->pages[g_Video->drawing_page]
                + (size_t)((uint16_t)(offset + lane) & 0x7fff) * 8;
            const uint8_t bits = (uint8_t)(mask >> (lane * 8));
            for (unsigned bit = 0; bit < 8; bit++) {
                if ((bits & (0x80u >> bit)) != 0) {
                    pixels[bit] = color;
                }
            }
        }
        offset = (uint16_t)(offset + 80);
    }
}

static void M_Particles(const uint8_t color)
{
    Draw_ChargerSetColor(color);
    for (size_t i = 0; i < WEATHER_PARTICLE_COUNT; i++) {
        WEATHER_PARTICLE *const p = &m_Weather.particles[i];
        if (p->state != ENTITY_ACTIVE) {
            continue;
        }
        ENTITY_POINT *const point = &p->position[g_PlayfieldPages->back];
        point->x = Math16_Wrap(point->x - p->speed);
        point->y = Math16_Wrap(point->y + p->speed);
        if (point->x < 32) {
            p->state = ENTITY_REMOVE;
        } else if (point->y < 384 && point->x < 416) {
            uint16_t top = (uint16_t)(point->y + g_PlayfieldPages->scroll);
            if (top >= 400) {
                top -= 400;
            }
            M_Dot(point->x, top, color);
        }
    }
    Draw_ChargerOff();
}

static void M_Storm(const bool reduce_effects)
{
    if (m_Weather.storm_frame < 999 && m_Weather.storm_frame != 0) {
        m_Weather.storm_frame = Math16_Wrap(m_Weather.storm_frame + 1);
        const int16_t frame = m_Weather.storm_frame;
        Palette_SetColor(
            8, 176, (uint8_t)(frame / 16 + 144), (uint8_t)(frame / 8 + 144));
        const uint8_t thirteen = (uint8_t)(160 - frame / 16);
        Palette_SetColor(13, thirteen, thirteen, (uint8_t)(255 - frame / 4));
        if (thirteen <= 128) {
            m_Weather.storm_frame = 1000;
            Draw_ClipSetPlayfield();
            Palette_SetColor(14, 224, 192, 176);
            Effects_SetSparkDrift(-1);
            m_Weather.lightning_frame = 1;
        }
        Palette_Show();
        return;
    }
    if (m_Weather.storm_frame >= 1000) {
        M_Lightning();
        m_Weather.storm_frame = Math16_Wrap(m_Weather.storm_frame + 1);
        if (1002 + reduce_effects * 2 < m_Weather.storm_frame) {
            const int16_t left = (Random_RingU16() % 640) + 48;
            M_Add(left);
            m_Weather.storm_frame = 1000;
        }
        M_Particles(8);
    }
}

static void M_Rain(void)
{
    if (m_Weather.rain_clip_reset) {
        Draw_ClipSetPlayfield();
        m_Weather.rain_clip_reset = false;
        Effects_SetSparkDrift(-1);
    }
    m_Weather.rain_frame++;
    if ((m_Weather.rain_frame & 1) == 0) {
        const int16_t left = (Random_RingU16() % 640) + 48;
        M_Add(left);
    }
    M_Lightning();
    M_Particles(3);
}

static void M_Vortex(uint8_t *const slowdown)
{
    m_Weather.vortex_frame++;
    const uint16_t frame = m_Weather.vortex_frame;
    if (frame < 168) {
        return;
    }
    if (frame == 168) {
        Audio_PlayEffect(SOUND_EFFECT_BLAST);
    } else if (frame < 200) {
        if (frame <= 180) {
            Palette_SetTone((frame & 1) * 70 + 100);
        }
        const uint16_t offset = frame & 1;
        Video_SetSplit(
            400 - g_PlayfieldPages->scroll,
            g_PlayfieldPages->scroll * 40 + offset, offset);
        *slowdown = 3;
        m_Weather.center_x = 224;
        m_Weather.center_y = 200;
        m_Weather.radius = 0;
        m_Weather.angle = 0;
    } else if (frame < 1000) {
        if (frame == 200) {
            *slowdown = 1;
        }
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        if (frame < 400) {
            r = (uint8_t)(200 - (frame >> 1));
            m_Weather.radius = frame - 200;
            m_Weather.angle++;
        } else if (frame < 600) {
            g = (uint8_t)(44 - (frame >> 1));
            m_Weather.radius = frame - 400;
            m_Weather.angle--;
        } else if (frame < 800) {
            b = (uint8_t)(144 - (frame >> 1));
            m_Weather.radius = frame - 600;
            m_Weather.angle++;
        } else {
            r = b = (uint8_t)(244 - (frame >> 1));
            m_Weather.radius = frame - 800;
            m_Weather.angle--;
        }
        Palette_SetColor(0, r, g, b);
    } else {
        m_Weather.vortex_frame = 200;
    }
    Palette_Show();
    Draw_ChargerSetColor(7);
    for (unsigned i = 0; i < 64; i++) {
        const uint8_t angle = m_Weather.angle + i * 4;
        const int16_t left =
            Math16_PolarX(m_Weather.center_x, m_Weather.radius, angle);
        const int16_t top =
            Math16_PolarY(m_Weather.center_y, m_Weather.radius, angle);
        m_Weather.dots[g_PlayfieldPages->back][i] =
            (ENTITY_POINT) { left, top };
        uint16_t rolled = (uint16_t)(top + g_PlayfieldPages->scroll);
        if (rolled >= 400) {
            rolled -= 400;
        }
        Draw_BoxFill(g_DrawClip, left, (int16_t)rolled, left, (int16_t)rolled);
    }
    Draw_ChargerOff();
}

static void M_Portal(void)
{
    if (g_PlayfieldPages->back != 0) {
        return;
    }
    ASSERT(g_Background->cache.mode != TILE_BLACK);
    ASSERT(g_Video->drawing_page == 0);
    Background_Mark(g_PlayfieldPages->scroll, 176, 156, 96, 96);
    Background_RestoreIntensity();
    m_Weather.portal_top = (uint16_t)(152 + g_PlayfieldPages->scroll);
    if (m_Weather.portal_top >= 400) {
        m_Weather.portal_top -= 400;
    }
    uint16_t top = m_Weather.portal_top;
    uint8_t *const page = g_Video->pages[0];
    for (unsigned tile_row = 0; tile_row < 6; tile_row++) {
        for (unsigned column = 0; column < 6; column++) {
            uint16_t source = Background_Source(tile_row * 16 + column);
            ASSERT((uint32_t)source + 15 * 80 + 1 < VIDEO_PLANE_SIZE);
            uint16_t destination =
                (uint16_t)((176 + column * 16) / 8 + top * 80);
            for (unsigned row = 0; row < 16; row++) {
                uint8_t pixels[16];
                memcpy(pixels, page + source * 8, sizeof(pixels));
                const unsigned swap = ((source ^ destination) & 1) * 8;
                for (unsigned pixel = 0; pixel < 16; pixel++) {
                    page[destination * 8 + pixel] |= pixels[pixel ^ swap] & 8;
                }
                source += 80;
                destination += 80;
                if (destination > 32000) {
                    destination -= 32000;
                }
            }
        }
        top += 16;
        if (top >= 400) {
            top -= 400;
        }
    }
    Draw_ChargerOff();
}

void Effects_InitWeather(void)
{
    memset(&m_Weather, 0, sizeof(m_Weather));
    m_Weather.rain_clip_reset = true;
}

void Effects_ResetWeatherStage(const uint8_t stage)
{
    m_Weather.stage = stage;
    m_Weather.vortex_frame = 0;
}

void Effects_InvalidateWeather(void)
{
    ASSERT(g_PlayfieldPages->back < 2 && g_PlayfieldPages->front < 2);
    if (m_Weather.stage < 2) {
        for (size_t i = 0; i < WEATHER_PARTICLE_COUNT; i++) {
            WEATHER_PARTICLE *const p = &m_Weather.particles[i];
            if (p->state == ENTITY_FREE) {
                continue;
            }
            const ENTITY_POINT point = p->position[g_PlayfieldPages->back];
            Background_Mark(g_PlayfieldPages->scroll, point.x, point.y, 2, 3);
            if (p->state == ENTITY_REMOVE) {
                p->state = ENTITY_FREE;
            } else {
                p->position[g_PlayfieldPages->back] =
                    p->position[g_PlayfieldPages->front];
            }
        }
    } else if (m_Weather.stage == 2) {
        for (unsigned i = 0; i < 64; i++) {
            const ENTITY_POINT point =
                m_Weather.dots[g_PlayfieldPages->back][i];
            Background_Mark(g_PlayfieldPages->scroll, point.x, point.y, 1, 2);
        }
    }
}

void Effects_UpdateWeather(
    const uint8_t stage, const bool reduce_effects, uint8_t *const slowdown)
{
    m_Weather.stage = stage;
    if (stage == 0) {
        M_Storm(reduce_effects);
    } else if (stage == 1) {
        M_Rain();
    } else if (stage == 2) {
        M_Vortex(slowdown);
    } else if (stage == 3) {
        M_Portal();
    }
}

void Effects_StartStorm(void)
{
    m_Weather.storm_frame = 1;
}

void Effects_StartLightning(void)
{
    m_Weather.lightning_frame = 1;
}

void Effects_StopLightning(void)
{
    m_Weather.lightning_frame = 0;
}
