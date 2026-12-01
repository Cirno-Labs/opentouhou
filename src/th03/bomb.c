#include "th03/bomb.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/effects.h"
#include "th03/session.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    BOMB_IDLE,
    BOMB_START,
    BOMB_RUNNING,
} BOMB_STATE;

typedef struct {
    MATH16_VECTOR center;
    int16_t velocity_y;
    bool active;
} REIMU_PARTICLE;

typedef struct {
    int16_t x;
    uint8_t image;
} MIMA_COLUMN;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
} ELLEN_PARTICLE;

typedef struct {
    REIMU_PARTICLE reimu[2][32];
    MIMA_COLUMN mima[2][8];
    ELLEN_PARTICLE ellen[2][8];
    MATH16_VECTOR marisa_point;
    int16_t ellen_spawn_count;
    int16_t kotohime_y;
    int16_t rikako_offset;
    uint8_t kana_angle;
    uint8_t frame[2];
    uint8_t characters[2];
    BOMB_STATE state[2];
} BOMBS;

static BOMBS m_Bombs;

static const uint8_t m_YumemiTriangleAngles[6] = { 192, 21, 107, 64, 235, 149 };

static const int8_t m_RikakoBeamFactors[4] = { -1, 1, -2, 2 };

static void M_Color(
    const uint8_t player, const int16_t red, const int16_t green,
    const int16_t blue)
{
    Palette_SetColor(player, (uint8_t)red, (uint8_t)green, (uint8_t)blue);
}

static void M_Gray(const uint8_t player, const int16_t value)
{
    M_Color(player, value, value, value);
}

static void M_Advance(MATH16_VECTOR *const p, const MATH16_VECTOR v)
{
    p->x = Math16_Wrap(p->x + v.x);
    p->y = Math16_Wrap(p->y + v.y);
}

static bool M_Outside(const MATH16_VECTOR p)
{
    return p.x <= -512 || p.x >= 5120 || p.y <= -512 || p.y >= 6400;
}

static int16_t M_ScreenX(
    const uint8_t player, const int16_t x, const int16_t shift)
{
    return Math16_Wrap(16 + player * 320 + Math16_ToPixel(x) + shift);
}

static void M_Effect(
    const uint8_t player, const int16_t x, const int16_t y, const int16_t shift)
{
    Effects_AddExplosion(player, (MATH16_VECTOR) { x, y }, shift);
}

static void M_Sprite(
    const PI_IMAGE *const picture, const uint16_t x, const uint16_t y,
    const uint16_t width, const uint16_t height, const int16_t left,
    const int16_t top, const CLIP *const clip)
{
    ASSERT(picture->width == 320 && x + width <= 320);
    ASSERT(y + height * 2 <= picture->height);
    const SPRITE_VIEW sprite = {
        .pixels = picture->pixels + y * 320 + x,
        .width = width,
        .height = height,
        .stride = 640,
    };
    Draw_BattleSprite(&sprite, clip, left, top, -1, DRAW_REPLACE, 0xffff);
}

static void M_Shake(const uint8_t player, int16_t shifts[2])
{
    shifts[player] = (m_Bombs.frame[player] & 3) < 2 ? 4 : -4;
}

static void M_Fade(const uint8_t player, int16_t shifts[2])
{
    shifts[player] = 0;
    const uint8_t value = (uint8_t)(255 - m_Bombs.frame[player] * 8);
    M_Color(player, value * 2, value * 2, value);
}

static void M_Prepare(
    const uint8_t player, RANDOM *const random, int16_t shifts[2])
{
    const uint8_t frame = m_Bombs.frame[player];
    switch (m_Bombs.characters[player]) {
    case CHARACTER_REIMU:
        if (frame < 64) {
            if (frame < 32) {
                REIMU_PARTICLE *const particle = &m_Bombs.reimu[player][frame];
                particle->active = true;
                particle->velocity_y =
                    -96 - (int16_t)(Random_RingU16(random) & 127);
                particle->center =
                    (MATH16_VECTOR) { Random_RingU16(random) % 4608, 6144 };
            }
            M_Color(player, frame * 4, frame * 3, frame * 3);
        } else if (frame < 112) {
            if ((frame & 1) != 0) {
                Audio_PlayEffect(16);
            }
            Palette_SetToneQuiet(frame <= 96 ? (frame & 1) * 80 + 100 : 100);
            M_Shake(player, shifts);
        } else {
            shifts[player] = 0;
            M_Gray(player, 255 - frame * 8);
        }
        break;
    case CHARACTER_MIMA:
        if (frame <= 80) {
            M_Gray(player, -frame * 3);
        } else if (frame < 144) {
            if ((frame & 1) == 0) {
                Audio_PlayEffect(16);
            }
            M_Color(player, (frame & 1) != 0 ? 0 : 100, 0, 0);
            if (frame % 8 == 0) {
                M_Effect(player, 2304, 2944, shifts[player]);
            }
            M_Shake(player, shifts);
        } else {
            shifts[player] = 0;
            M_Gray(player, 255 - frame * 8);
        }
        break;
    case CHARACTER_MARISA:
        if (frame < 64) {
            M_Gray(player, -frame * 4);
        } else if (frame < 128) {
            if ((frame & 1) != 0) {
                Audio_PlayEffect(16);
            }
            M_Shake(player, shifts);
            if (frame % 8 == 0) {
                m_Bombs.marisa_point.x = Random_RingU16(random) % 4608;
                m_Bombs.marisa_point.y = Random_RingU16(random) % 5888;
                M_Effect(
                    player, m_Bombs.marisa_point.x, m_Bombs.marisa_point.y,
                    shifts[player]);
                m_Bombs.marisa_point = (MATH16_VECTOR) {
                    M_ScreenX(player, m_Bombs.marisa_point.x, shifts[player]),
                    Math16_ToPixel(m_Bombs.marisa_point.y) + 16,
                };
            }
        } else {
            shifts[player] = 0;
            M_Gray(player, 255 - frame * 8);
        }
        break;
    case CHARACTER_ELLEN:
        if (frame < 64) {
            M_Color(player, frame * 4, frame * 2, frame * 2);
            m_Bombs.ellen_spawn_count = 0;
        } else if (frame < 128) {
            if ((frame & 1) != 0) {
                Audio_PlayEffect(10);
                M_Color(player, 255, 128, 128);
            } else {
                M_Color(player, 0, 0, 32);
            }
            M_Shake(player, shifts);
            if (frame % 4 == 0) {
                M_Effect(player, 2304, 2944, shifts[player]);
                if (m_Bombs.ellen_spawn_count < 8) {
                    m_Bombs.ellen[player][m_Bombs.ellen_spawn_count++]
                        .center.x = 9999;
                }
            }
        } else {
            shifts[player] = 0;
            const uint8_t value = (uint8_t)(255 - frame * 8);
            M_Color(player, value * 2, value, value);
        }
        break;
    case CHARACTER_KOTOHIME:
        if (frame < 64) {
            M_Color(player, frame * 3 + 64, frame * 3 + 32, frame * 3);
            if (frame % 8 == 0) {
                m_Bombs.kotohime_y = frame * 92 + 92;
                M_Effect(
                    player, 4536 - frame * 72, m_Bombs.kotohime_y,
                    shifts[player]);
            }
        } else if (frame < 128) {
            M_Shake(player, shifts);
            if ((frame & 3) < 2) {
                Audio_PlayEffect(10);
                Palette_SetToneQuiet(170);
            } else {
                Palette_SetToneQuiet(100);
            }
            if (frame % 8 == 0) {
                for (int16_t x = 0; x <= 4608; x += 1536) {
                    M_Effect(player, x, m_Bombs.kotohime_y, shifts[player]);
                }
                m_Bombs.kotohime_y = Math16_Wrap(m_Bombs.kotohime_y - 736);
            }
        } else {
            Palette_SetToneQuiet(100);
            M_Fade(player, shifts);
        }
        break;
    case CHARACTER_KANA:
        if (frame < 64) {
            M_Gray(player, 64 - frame);
            if (frame % 8 == 0) {
                Effects_AddConvergence(
                    player, (MATH16_VECTOR) { 2304, 2944 }, shifts[player]);
            }
            m_Bombs.kana_angle = 0;
        } else if (frame < 128) {
            M_Shake(player, shifts);
            if ((frame & 3) < 2) {
                Audio_PlayEffect(10);
                M_Gray(player, 160);
            } else {
                M_Gray(player, 0);
            }
            if (frame % 4 == 0) {
                for (size_t i = 0; i < 2; i++) {
                    const MATH16_VECTOR vector =
                        Math16_Vector(144, m_Bombs.kana_angle);
                    M_Effect(
                        player, (144 + vector.x) * 16, (184 + vector.y) * 16,
                        shifts[player]);
                    m_Bombs.kana_angle = 128 - m_Bombs.kana_angle;
                }
                m_Bombs.kana_angle += 16;
            }
        } else {
            M_Fade(player, shifts);
        }
        break;
    case CHARACTER_RIKAKO:
        if (frame < 64) {
            M_Gray(player, frame * 4);
            m_Bombs.rikako_offset = 0;
        } else if (frame < 128) {
            M_Shake(player, shifts);
            m_Bombs.rikako_offset = Math16_Wrap(m_Bombs.rikako_offset + 65);
            if (m_Bombs.rikako_offset >= 1152) {
                m_Bombs.rikako_offset = 0;
            }
            if (frame % 8 == 0) {
                for (int16_t x = Random_RingU16(random) & 1023; x <= 4608;
                     x += 1536) {
                    M_Effect(player, x, 5888, shifts[player]);
                }
            }
            if (frame % 4 == 0) {
                Audio_PlayEffect(5);
            }
        } else {
            M_Fade(player, shifts);
        }
        break;
    case CHARACTER_CHIYURI:
        if (frame < 64) {
            M_Gray(player, 255 - frame * 4);
            if (frame % 8 == 0) {
                Effects_AddConvergence(
                    player, (MATH16_VECTOR) { 2304, 2944 }, shifts[player]);
            }
        } else if (frame < 144) {
            M_Shake(player, shifts);
            Palette_SetToneQuiet((frame & 3) < 2 ? 60 : 120);
            if (frame % 16 == 0) {
                Audio_PlayEffect(10);
                const int16_t distance = (frame - 64) * 32;
                const MATH16_VECTOR centers[4] = {
                    { 2304 - distance, 2944 },
                    { 2304 + distance, 2944 },
                    { 2304, 2944 - distance },
                    { 2304, 2944 + distance },
                };
                for (size_t i = 0; i < 4; i++) {
                    Effects_AddRotatingQuad(
                        player, centers[i], shifts[player], random);
                }
            }
        } else {
            Palette_SetToneQuiet(100);
            M_Fade(player, shifts);
        }
        break;
    case CHARACTER_YUMEMI:
        if (frame <= 64) {
            M_Gray(player, frame * 4);
        } else if (frame < 144) {
            if (frame % 8 == 0) {
                Audio_PlayEffect(5);
                Palette_SetToneQuiet(140);
                Effects_AddRotatingQuad(
                    player, (MATH16_VECTOR) { 2304, 2944 }, shifts[player],
                    random);
            } else {
                Palette_SetToneQuiet(60);
            }
            M_Shake(player, shifts);
        } else {
            Palette_SetToneQuiet(100);
            shifts[player] = 0;
            M_Gray(player, 255 - frame * 8);
        }
        break;
    }
}

void Bomb_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memset(&m_Bombs, 0, sizeof(m_Bombs));
    memcpy(m_Bombs.characters, characters, sizeof(m_Bombs.characters));
}

bool Bomb_IsActive(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Bombs.state[player] != BOMB_IDLE;
}

void Bomb_Activate(const uint8_t player)
{
    ASSERT(player < 2 && m_Bombs.state[player] == BOMB_IDLE);
    m_Bombs.state[player] = BOMB_START;
}

void Bomb_Update(
    const uint8_t player, RANDOM *const random, const GFX_COLOR palette[16])
{
    ASSERT(player < 2);
    if (!Bomb_IsActive(player)) {
        return;
    }
    const uint8_t character = m_Bombs.characters[player];
    if (m_Bombs.state[player] == BOMB_START) {
        m_Bombs.state[player] = BOMB_RUNNING;
        m_Bombs.frame[player] = 0;
        Audio_PlayEffect(character == CHARACTER_ELLEN ? 17 : 18);
        if (character == CHARACTER_REIMU) {
            for (size_t i = 0; i < 32; i++) {
                m_Bombs.reimu[player][i].active = false;
            }
        } else if (character == CHARACTER_MIMA) {
            for (size_t i = 0; i < 8; i++) {
                m_Bombs.mima[player][i].image = 0;
            }
        } else if (character == CHARACTER_ELLEN) {
            for (size_t i = 0; i < 8; i++) {
                m_Bombs.ellen[player][i].center.x = 19999;
            }
        }
    }
    const uint8_t frame = ++m_Bombs.frame[player];
    if (character == CHARACTER_REIMU) {
        for (size_t i = 0; i < 32; i++) {
            REIMU_PARTICLE *const particle = &m_Bombs.reimu[player][i];
            if (particle->active) {
                particle->center.y =
                    Math16_Wrap(particle->center.y + particle->velocity_y);
                if (particle->center.y <= -128) {
                    particle->center.y = 6144;
                    particle->velocity_y =
                        Math16_Wrap(particle->velocity_y + 8);
                }
            }
        }
    } else if (character == CHARACTER_MIMA) {
        const int16_t i = frame / 8 - 1;
        if (i < 8 && frame % 8 == 0) {
            m_Bombs.mima[player][i].x = Random_RingU16(random) % 4608;
            m_Bombs.mima[player][i].image = 1 + i / 3;
        }
    } else if (character == CHARACTER_ELLEN) {
        for (size_t i = 0; i < 8; i++) {
            ELLEN_PARTICLE *const particle = &m_Bombs.ellen[player][i];
            if (particle->center.x != 9999) {
                if (particle->center.x == 19999) {
                    continue;
                }
                M_Advance(&particle->center, particle->velocity);
                if (!M_Outside(particle->center)) {
                    continue;
                }
            }
            particle->center = (MATH16_VECTOR) { 2304, 2944 };
            particle->velocity =
                Math16_Vector(224, (uint8_t)Random_RingU16(random));
        }
    }
    if (frame >= 180) {
        m_Bombs.state[player] = BOMB_IDLE;
        const GFX_COLOR *const color = &palette[player];
        Palette_SetColor(player, color->red, color->green, color->blue);
    }
}

void Bomb_Draw(
    const uint8_t player, const BOMB_IMAGES *const images, RANDOM *const random,
    int16_t shifts[2])
{
    ASSERT(player < 2);
    if (!Bomb_IsActive(player)) {
        return;
    }
    const uint8_t character = m_Bombs.characters[player];
    const uint8_t frame = m_Bombs.frame[player];
    const int16_t offset = m_Bombs.rikako_offset;
    M_Prepare(player, random, shifts);
    const int16_t left = player * 320 + 16;
    const CLIP field = { left, 8, left + 287, 191 };
    const CLIP screen = { 0, 0, 639, 199 };
    if (character == CHARACTER_MIMA ? frame <= 80
                                    : character != CHARACTER_KANA
                && character != CHARACTER_YUMEMI && frame < 64) {
        Draw_BoxFill(
            &field, field.left, field.top, field.right, field.bottom, player);
    }
    bool portrait = false;
    int16_t portrait_left = left;
    switch (character) {
    case CHARACTER_REIMU:
        portrait = frame >= 64 && frame <= 96;
        break;
    case CHARACTER_MIMA:
        portrait = frame > 80 && frame < 144;
        portrait_left += shifts[player];
        if (frame <= 80) {
            for (size_t i = 0; i < 8; i++) {
                const MIMA_COLUMN *const column = &m_Bombs.mima[player][i];
                if (column->image == 0) {
                    break;
                }
                for (int16_t y = 16; y < 400; y += 16) {
                    M_Sprite(
                        images->normal, 224 + (column->image - 1) * 16, 0, 16,
                        8, M_ScreenX(player, column->x, shifts[player]), y,
                        &screen);
                }
            }
        }
        break;
    case CHARACTER_MARISA:
        portrait = frame >= 64 && frame < 128;
        portrait_left = (frame & 3) < 2 ? left : left - 8;
        break;
    case CHARACTER_ELLEN:
    case CHARACTER_KOTOHIME:
    case CHARACTER_KANA:
    case CHARACTER_RIKAKO:
        portrait = frame >= 64 && frame < 128;
        break;
    case CHARACTER_CHIYURI:
        portrait = frame >= 64 && frame < 144;
        break;
    case CHARACTER_YUMEMI:
        portrait = frame > 64 && frame < 144;
        if (frame <= 64) {
            const uint8_t triangles = frame > 32 ? 2 : 1;
            for (size_t triangle = 0; triangle < triangles; triangle++) {
                MATH16_VECTOR points[3];
                const int16_t radius = triangle != 0 ? 320 - frame * 3
                    : frame < 32                     ? 224 - frame * 3
                                                     : 128;
                for (size_t i = 0; i < 3; i++) {
                    const MATH16_VECTOR vector = Math16_Vector(
                        radius, m_YumemiTriangleAngles[triangle * 3 + i]);
                    points[i] = (MATH16_VECTOR) { left + 144 + vector.x,
                                                  (200 + vector.y) / 2 };
                }
                Draw_Triangle(
                    &field, points, triangle == 0 && frame >= 32 ? 7 : 8);
            }
        }
        break;
    }
    if (portrait) {
        Draw_Portrait(
            images->portrait, portrait_left, 16, false, player != 0,
            player != 0);
    }
    if (character == CHARACTER_REIMU && frame < 96) {
        for (size_t i = 0; i < 32; i++) {
            const REIMU_PARTICLE *const particle = &m_Bombs.reimu[player][i];
            if (particle->active) {
                M_Sprite(
                    images->normal, 192, 0, 16, 8,
                    M_ScreenX(player, particle->center.x, shifts[player]) - 8,
                    Math16_ToPixel(particle->center.y) + 8, &screen);
            }
        }
    } else if (character == CHARACTER_MARISA && portrait) {
        M_Sprite(
            images->extra, (frame & 3) < 2 ? 224 : 176, 80, 48, 24,
            m_Bombs.marisa_point.x - 24, m_Bombs.marisa_point.y - 24, &screen);
    } else if (character == CHARACTER_ELLEN && portrait) {
        const CLIP clip = { player * 320, 0, player * 320 + 319, 399 };
        for (size_t i = 0; i < 8; i++) {
            const ELLEN_PARTICLE *const particle = &m_Bombs.ellen[player][i];
            if (particle->center.x != 19999 && particle->center.x != 9999) {
                M_Sprite(
                    images->extra, 224, 0, 64, 32,
                    M_ScreenX(player, particle->center.x, 0) - 32,
                    Math16_ToPixel(particle->center.y) - 16, &clip);
            }
        }
    } else if (character == CHARACTER_RIKAKO && portrait) {
        for (size_t i = 0; i < 4; i++) {
            const int16_t x = M_ScreenX(
                player, Math16_Wrap(2304 + offset * m_RikakoBeamFactors[i]),
                shifts[player]);
            Draw_BoxFill(&screen, x, 8, x, 192, 15);
        }
    }
}
