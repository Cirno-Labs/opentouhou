#include "th03/bomb.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/video.h"
#include "th03/effect_pool.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    BOMB_IDLE,
    BOMB_START,
    BOMB_RUNNING,
} BOMB_STATE;

typedef struct {
    uint8_t frame[2];
    uint8_t characters[2];
    BOMB_STATE state[2];
} BOMBS;

static BOMBS m_Bombs;

// Each character's Bomb, indexed by character.
static const BOMB_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_BombReimu,
    [CHARACTER_MIMA] = &g_BombMima,
    [CHARACTER_MARISA] = &g_BombMarisa,
    [CHARACTER_ELLEN] = &g_BombEllen,
    [CHARACTER_KOTOHIME] = &g_BombKotohime,
    [CHARACTER_KANA] = &g_BombKana,
    [CHARACTER_RIKAKO] = &g_BombRikako,
    [CHARACTER_CHIYURI] = &g_BombChiyuri,
    [CHARACTER_YUMEMI] = &g_BombYumemi,
};

void Bomb_Color(
    const uint8_t player, const int16_t red, const int16_t green,
    const int16_t blue)
{
    Palette_SetColor(player, (uint8_t)red, (uint8_t)green, (uint8_t)blue);
}

void Bomb_Gray(const uint8_t player, const int16_t value)
{
    Bomb_Color(player, value, value, value);
}

int16_t Bomb_ScreenX(const uint8_t player, const int16_t x, const int16_t shift)
{
    return Math16_Wrap(16 + player * 320 + Math16_ToPixel(x) + shift);
}

void Bomb_Effect(
    const uint8_t player, const int16_t x, const int16_t y, const int16_t shift)
{
    EffectPool_AddExplosion(player, (MATH16_VECTOR) { x, y }, shift);
}

void Bomb_Sprite(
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

void Bomb_Shake(const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    shifts[player] = (frame & 3) < 2 ? 4 : -4;
}

void Bomb_Fade(const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    shifts[player] = 0;
    const uint8_t value = (uint8_t)(255 - frame * 8);
    Bomb_Color(player, value * 2, value * 2, value);
}

static const BOMB_STRATEGY *M_Strategy(const uint8_t player)
{
    return m_Strategies[m_Bombs.characters[player]];
}

void Bomb_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memset(&m_Bombs, 0, sizeof(m_Bombs));
    memcpy(m_Bombs.characters, characters, sizeof(m_Bombs.characters));
    for (size_t i = 0; i < CHARACTER_COUNT; i++) {
        if (m_Strategies[i]->init != nullptr) {
            m_Strategies[i]->init();
        }
    }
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

void Bomb_Update(const uint8_t player, const GFX_COLOR palette[16])
{
    ASSERT(player < 2);
    if (!Bomb_IsActive(player)) {
        return;
    }
    const BOMB_STRATEGY *const strategy = M_Strategy(player);
    if (m_Bombs.state[player] == BOMB_START) {
        m_Bombs.state[player] = BOMB_RUNNING;
        m_Bombs.frame[player] = 0;
        Audio_PlayEffect(strategy->sound);
        if (strategy->start != nullptr) {
            strategy->start(player);
        }
    }
    const uint8_t frame = ++m_Bombs.frame[player];
    if (strategy->update != nullptr) {
        strategy->update(player, frame);
    }
    if (frame >= 180) {
        m_Bombs.state[player] = BOMB_IDLE;
        const GFX_COLOR *const color = &palette[player];
        Palette_SetColor(player, color->red, color->green, color->blue);
    }
}

void Bomb_Draw(
    const uint8_t player, const BOMB_IMAGES *const images, int16_t shifts[2])
{
    ASSERT(player < 2);
    if (!Bomb_IsActive(player)) {
        return;
    }
    const BOMB_STRATEGY *const strategy = M_Strategy(player);
    const uint8_t frame = m_Bombs.frame[player];
    strategy->prepare(player, frame, shifts);
    const int16_t left = player * 320 + 16;
    const BOMB_DRAW draw = {
        .images = images,
        .field = { left, 8, left + 287, 191 },
        .screen = { 0, 0, 639, 199 },
        .left = left,
        .shift = shifts[player],
        .player = player,
        .frame = frame,
        .portrait =
            frame >= strategy->portrait_start && frame < strategy->portrait_end,
    };
    if (frame < strategy->flash_end) {
        const CLIP *const field = &draw.field;
        Draw_BoxFill(
            field, field->left, field->top, field->right, field->bottom,
            player);
    }
    int16_t portrait_left = left;
    if (strategy->draw_under != nullptr) {
        portrait_left = strategy->draw_under(&draw);
    }
    if (draw.portrait) {
        Draw_Portrait(
            images->portrait, portrait_left, 16, false, player != 0,
            player != 0);
    }
    if (strategy->draw_over != nullptr) {
        strategy->draw_over(&draw);
    }
}
