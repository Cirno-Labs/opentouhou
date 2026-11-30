#include "th03/hud.h"

#include "th03/display/draw.h"
#include "th03/display/text.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    HUD_INTRO_VIEW view;
    uint8_t number;
    bool story;
} HUD;

static HUD m_Hud;

static void M_Strip(
    const BFNT *const patterns, int16_t left, const int16_t top,
    const uint8_t image, const uint8_t row)
{
    const uint8_t *const pixels = patterns->pixels + image * 32 * 16 + row * 32;
    for (uint8_t column = 0; column < 4; column++, left += 8) {
        if (left >= 624) {
            break;
        }
        if (left < 0) {
            continue;
        }
        for (uint8_t bit = 0; bit < 8; bit++) {
            if ((pixels[column * 8 + bit] & 2) != 0) {
                Draw_Pixel(left + bit, top, 15);
            }
        }
    }
}

void Hud_Init(void)
{
    memset(&m_Hud, 0, sizeof(m_Hud));
}

void Hud_DrawLives(const TEXT_GLYPH gaiji[256], const uint8_t lives)
{
    for (uint8_t i = 0; i < lives; i++) {
        const int16_t column = 36 - i * 2;
        Text_PutGlyph((uint8_t)column, 2, &gaiji[2], TEXT_WHITE);
    }
}

void Hud_BeginIntro(const SESSION_MODE mode, const uint8_t number)
{
    ASSERT(number < 10);
    m_Hud.story = mode == SESSION_STORY;
    m_Hud.number = number;
    m_Hud.view.state = HUD_INTRO_RESET;
}

HUD_INTRO_VIEW Hud_GetIntroView(void)
{
    return m_Hud.view;
}

void Hud_UpdateIntro(RANDOM *const random)
{
    HUD_INTRO_VIEW *const view = &m_Hud.view;
    if (view->state == HUD_INTRO_RESET) {
        view->frame = 0;
        for (int16_t i = 0; i < 16; i++) {
            HUD_PARTICLE *const particle = &view->particles[i];
            particle->center = (MATH16_VECTOR) { -288 + i * 8, 84 + i };
            particle->velocity = 8;
            particle->active = 1;
        }
        view->phase = HUD_INTRO_SLIDE;
        view->image = m_Hud.story ? 0 : 4;
        view->state = HUD_INTRO_RUNNING;
        view->left = 0;
    }
    switch (view->phase) {
    case HUD_INTRO_SLIDE:
        for (size_t i = 0; i < 16; i++) {
            HUD_PARTICLE *const particle = &view->particles[i];
            if (particle->active == 0) {
                continue;
            }
            particle->center.x =
                Math16_Wrap(particle->center.x + particle->velocity);
            if (particle->active == 1) {
                if (particle->center.x >= 96) {
                    particle->active = 2;
                }
            } else if (particle->center.x <= 64) {
                particle->center.x = 64;
                particle->active = 0;
                if (i == 0) {
                    view->phase = HUD_INTRO_BANNER;
                }
            } else {
                particle->velocity = Math16_Wrap(particle->velocity - 1);
            }
        }
        break;
    case HUD_INTRO_BANNER:
        view->frame = Math16_Wrap(view->frame + 1);
        if (view->frame > 86) {
            view->phase = HUD_INTRO_CREATE_STARS;
        }
        break;
    case HUD_INTRO_CREATE_STARS:
        for (uint8_t side = 0; side < 2; side++) {
            for (uint8_t i = 0; i < 64; i++) {
                HUD_PARTICLE *const particle = &view->particles[side * 64 + i];
                particle->center.x = (side == 0 ? 0x600 : 0x1a00) + i * 32;
                particle->center.y = (Random_Ring(random) & 511) + 0xa80;
                particle->angle = (uint8_t)Random_Ring(random);
                particle->turn_early = Random_Next(random) % 3;
                particle->turn_late = Random_Next(random) % 3;
                particle->active = 1;
            }
        }
        view->phase = HUD_INTRO_MOVE_STARS;
        view->frame = 0;
        break;
    case HUD_INTRO_MOVE_STARS:
        view->frame = Math16_Wrap(view->frame + 1);
        if (view->frame >= 64) {
            view->phase = HUD_INTRO_FINISH;
        }
        for (size_t i = 0; i < 128; i++) {
            HUD_PARTICLE *const particle = &view->particles[i];
            if (particle->active == 0) {
                continue;
            }
            particle->center.x = Math16_Wrap(
                particle->center.x + Math16_PolarX(0, 80, particle->angle));
            particle->center.y = Math16_Wrap(
                particle->center.y + Math16_PolarY(0, 80, particle->angle));
            if (particle->center.x < 0 || particle->center.x >= 0x2700
                || particle->center.y < 0 || particle->center.y >= 0x1800) {
                particle->active = 0;
            } else {
                const int16_t turn = view->frame < 32 ? particle->turn_early
                                                      : particle->turn_late;
                particle->angle = (uint8_t)(particle->angle + (turn - 1) * 4);
            }
        }
        break;
    case HUD_INTRO_FINISH:
        view->state = HUD_INTRO_STOPPED;
        break;
    }
}

void Hud_DrawIntro(const BFNT *const patterns)
{
    HUD_INTRO_VIEW *const view = &m_Hud.view;
    if (view->state != HUD_INTRO_RUNNING) {
        return;
    }
    ASSERT(
        patterns->width == 32 && patterns->height == 16
        && patterns->count == 22);
    switch (view->phase) {
    case HUD_INTRO_SLIDE:
        for (uint8_t i = 0; i < 16; i++) {
            const HUD_PARTICLE *const particle = &view->particles[i];
            for (uint8_t part = 0; part < 4; part++) {
                M_Strip(
                    patterns, particle->center.x + part * 32,
                    particle->center.y, view->image + part, i);
                M_Strip(
                    patterns, 544 - particle->center.x - part * 32,
                    particle->center.y, view->image + 3 - part, i);
            }
        }
        view->left = view->particles[15].center.x;
        break;
    case HUD_INTRO_BANNER: {
        const int16_t start = m_Hud.story ? 56 : 64;
        if (view->frame >= 24 && view->frame < start) {
            Draw_Pattern(patterns, 12 + m_Hud.number, 208, 84);
            Draw_Pattern(patterns, 12 + m_Hud.number, 544, 84);
        } else if (view->frame == start) {
            view->left = 96;
            view->image = 8;
        }
        for (uint8_t side = 0; side < 2; side++) {
            for (uint8_t part = 0; part < 4; part++) {
                Draw_Pattern(
                    patterns, view->image + part,
                    view->left + side * 320 + part * 32, 84);
            }
        }
        break;
    }
    case HUD_INTRO_MOVE_STARS:
        for (size_t i = 0; i < 128; i++) {
            const HUD_PARTICLE *const particle = &view->particles[i];
            if (particle->active != 0) {
                const int32_t x = (uint16_t)particle->center.x >> 4;
                const int32_t y = (uint16_t)particle->center.y >> 5;
                Draw_Pixel(x, y, 15);
                Draw_Pixel(x + 1, y, 15);
            }
        }
        break;
    case HUD_INTRO_CREATE_STARS:
    case HUD_INTRO_FINISH:
        break;
    }
}
