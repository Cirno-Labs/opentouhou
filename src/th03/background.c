#include "th03/background.h"

#include "th03/display/draw.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

typedef enum {
    BACKGROUND_NONE,
    BACKGROUND_FIRST,
    BACKGROUND_SECOND,
} BACKGROUND_KIND;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t auxiliary;
    uint8_t speed;
    uint8_t image;
} BACKGROUND_PARTICLE;

typedef struct {
    BACKGROUND_PARTICLE particles[80];
    BACKGROUND_KIND kind;
    uint16_t phase_frame;
    uint8_t angle;
    bool periodic;
    bool drawing_periodic;
} BACKGROUND;

typedef struct {
    uint16_t left;
    uint16_t top;
    uint16_t height;
} IMAGE;

static const IMAGE m_Images[] = {
    {},
    { 496, 2, 3 },
    { 496, 18, 3 },
    { 496, 16, 8 },
    { 496, 0, 8 },
    { 512, 0, 8 },
    { 528, 0, 8 },
    { 544, 0, 8 },
};

static const CLIP m_Screen = { 0, 0, 639, 399 };
static BACKGROUND m_Background;

static uint8_t M_Count(void)
{
    return m_Background.kind == BACKGROUND_FIRST ? 48 : 50;
}

static void M_Velocity(BACKGROUND_PARTICLE *const particle)
{
    particle->velocity = Math16_Vector(particle->speed, m_Background.angle);
}

static void M_Move(BACKGROUND_PARTICLE *const particle)
{
    uint16_t x = (uint16_t)(particle->center.x + particle->velocity.x);
    uint16_t y = (uint16_t)(particle->center.y + particle->velocity.y);
    if (x < 128) {
        x = (uint16_t)(x + 9984);
    } else if (x > 10112) {
        x = (uint16_t)(x - 9984);
    }
    if (y < 224) {
        y = (uint16_t)(y + 5920);
    } else if (y > 6144) {
        y = (uint16_t)(y - 5920);
    }
    particle->center = (MATH16_VECTOR) { Math16_Wrap(x), Math16_Wrap(y) };
}

void Background_Begin(RANDOM *const random, const uint8_t character)
{
    ASSERT(character < CHARACTER_COUNT);
    memset(&m_Background, 0, sizeof(m_Background));
    m_Background.kind = character == CHARACTER_REIMU
            || character == CHARACTER_MIMA || character == CHARACTER_RIKAKO
        ? BACKGROUND_FIRST
        : BACKGROUND_SECOND;
    m_Background.angle = 64;
    for (uint8_t i = 0; i < M_Count(); i++) {
        BACKGROUND_PARTICLE *const particle = &m_Background.particles[i];
        particle->center.x = Random_Next(random) % 10240;
        particle->center.y = Random_Next(random) % 6400;
        particle->velocity.y = 16;
        particle->speed = m_Background.kind == BACKGROUND_FIRST ? 32 : 16;
        if (m_Background.kind == BACKGROUND_FIRST) {
            particle->image = (Random_Next(random) & 1) != 0 ? 2 : 1;
            particle->auxiliary = Random_Next(random) % 4000;
        } else {
            particle->image = i < 40 ? 3 : 4;
        }
    }
}

void Background_ResetVelocity(void)
{
    m_Background.angle = 64;
    for (size_t i = 0; i < 80; i++) {
        M_Velocity(&m_Background.particles[i]);
    }
}

void Background_Update(
    RANDOM *const random, const uint32_t frame, const uint16_t result_frame)
{
    if (m_Background.kind == BACKGROUND_NONE) {
        return;
    }
    m_Background.drawing_periodic = m_Background.periodic;
    const uint16_t phase = result_frame % 4096;
    m_Background.phase_frame = phase;
    if (!m_Background.periodic) {
        m_Background.angle = 64;
        for (uint8_t i = 0; i < M_Count(); i++) {
            BACKGROUND_PARTICLE *const particle = &m_Background.particles[i];
            if (m_Background.kind == BACKGROUND_FIRST || i < 40) {
                particle->velocity.y = Math16_Wrap(
                    particle->velocity.y + (Random_Next(random) & 1));
            }
            particle->speed = (uint8_t)particle->velocity.y;
            M_Move(particle);
        }
        if (frame > (m_Background.kind == BACKGROUND_FIRST ? 128u : 144u)) {
            m_Background.periodic = true;
        }
        return;
    }
    int16_t turn = 0;
    if (phase >= 1024 && phase < 1280) {
        if (phase % 8 == 0) {
            turn = 1;
        }
    } else if (phase >= 2048 && phase < 2304) {
        if (phase % 4 == 0) {
            turn = -1;
        }
    } else if (phase >= 3072 && phase < 4064) {
        turn = (phase & 127) < 64 ? 1 : -1;
    }
    m_Background.angle = (uint8_t)(m_Background.angle + turn);
    for (uint8_t i = 0; i < M_Count(); i++) {
        M_Move(&m_Background.particles[i]);
        if (turn != 0) {
            M_Velocity(&m_Background.particles[i]);
        }
    }
}

void Background_Draw(const PI_IMAGE *const enemy)
{
    if (m_Background.kind == BACKGROUND_NONE) {
        return;
    }
    ASSERT(enemy->width == 640 && enemy->height == 192);
    for (uint8_t i = 0; i < 24; i++) {
        const MATH16_VECTOR center = m_Background.particles[i].center;
        const int16_t x = Math16_ToPixel(center.x);
        const int16_t y = Math16_ToPixel(center.y) / 2;
        const uint8_t color = m_Background.kind == BACKGROUND_FIRST ? 10 : 13;
        Draw_Pixel(x, y, color);
        Draw_Pixel(x + 1, y, color);
    }
    for (uint8_t i = 24; i < M_Count(); i++) {
        const BACKGROUND_PARTICLE *const particle = &m_Background.particles[i];
        uint8_t image = particle->image;
        if (m_Background.kind == BACKGROUND_SECOND
            && m_Background.drawing_periodic && i >= 40) {
            image += (m_Background.phase_frame & 31) >> 3;
        }
        const IMAGE source = m_Images[image];
        const SPRITE_VIEW sprite = {
            .pixels = enemy->pixels + source.top * 640 + source.left,
            .width = 16,
            .height = source.height,
            .stride = 1280,
        };
        const bool clipped = m_Background.kind == BACKGROUND_FIRST
            && !m_Background.drawing_periodic;
        Draw_BattleSprite(
            &sprite, clipped ? &m_Screen : nullptr,
            Math16_ToPixel(particle->center.x),
            Math16_ToPixel(particle->center.y), -1, DRAW_REPLACE, 0xffff);
    }
}
