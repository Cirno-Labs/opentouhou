#include "th04/display/palette.h"

#include "core/base/assert.h"

#include <string.h>

static PALETTE_STATE m_Palette;

const PALETTE_STATE *const g_Palette = &m_Palette;

static const int16_t m_Starts[] = { 0, 100, 200, 100 };
static const int16_t m_Targets[] = { 100, 0, 100, 200 };

static uint8_t M_Component(
    const uint8_t value, const int32_t factor, const uint8_t invert)
{
    return (uint8_t)(((value ^ invert) * factor / 100) ^ invert);
}

static uint8_t M_LcdLevel(
    const uint8_t *const color, const int32_t factor, const uint8_t invert)
{
    const uint8_t red = M_Component((color[0] >> 4) & invert, factor, invert);
    const uint8_t green = M_Component(color[1] >> 4, factor, invert);
    const uint8_t blue = M_Component(color[2] & invert, factor, invert);
    const uint8_t maximum =
        red > green ? (red > blue ? red : blue) : (green > blue ? green : blue);
    const int32_t level =
        (((2 * red + 4 * green + blue + maximum) * 3 / 20) + 1) / 2 - 2;
    return level < 0 ? 0 : (uint8_t)level;
}

void Palette_GetDefaultColors(uint8_t colors[16][3])
{
    for (uint8_t i = 0; i < 16; i++) {
        const uint8_t value = i < 8 ? 255 : 170;
        colors[i][0] = i == 8 ? 119 : (i & 2) != 0 ? value : 0;
        colors[i][1] = i == 8 ? 119 : (i & 4) != 0 ? value : 0;
        colors[i][2] = i == 8 ? 119 : (i & 1) != 0 ? value : 0;
    }
}

void Palette_Init(void)
{
    memset(&m_Palette, 0, sizeof(m_Palette));
    Palette_GetDefaultColors(m_Palette.colors);
    m_Palette.tone = 100;
}

void Palette_Import(const GFX_COLOR colors[16])
{
    for (size_t i = 0; i < 16; i++) {
        m_Palette.colors[i][0] = colors[i].red;
        m_Palette.colors[i][1] = colors[i].green;
        m_Palette.colors[i][2] = colors[i].blue;
    }
}

void Palette_Show(void)
{
    const int32_t tone = m_Palette.tone < 0 //
        ? 0
        : m_Palette.tone > 200 //
            ? 200
            : m_Palette.tone;
    const uint8_t invert = tone > 100 ? 15 : 0;
    const int32_t factor = tone > 100 ? 200 - tone : tone;
    for (uint8_t i = 0; i < 16; i++) {
        if (m_Palette.output == PALETTE_ANALOG) {
            Video_SetDac(
                i, M_Component(m_Palette.colors[i][0] >> 4, factor, invert),
                M_Component(m_Palette.colors[i][1] >> 4, factor, invert),
                M_Component(m_Palette.colors[i][2] >> 4, factor, invert));
        } else {
            const uint8_t polarity =
                m_Palette.output == PALETTE_LCD_NEGATIVE ? 255 : 0;
            const uint8_t level =
                M_LcdLevel(m_Palette.colors[i], factor, invert) ^ polarity;
            Video_SetDac(
                i, (level & 2) != 0 ? 15 : 0, (level & 4) != 0 ? 15 : 0,
                (level & 1) != 0 ? 15 : 0);
        }
    }
}

void Palette_SetTone(const int16_t tone)
{
    m_Palette.tone = tone;
    Palette_Show();
}

void Palette_SetToneQuiet(const int16_t tone)
{
    m_Palette.tone = tone;
}

void Palette_SetColor(
    const uint8_t index, const uint8_t red, const uint8_t green,
    const uint8_t blue)
{
    ASSERT(index < 16);
    m_Palette.colors[index][0] = red;
    m_Palette.colors[index][1] = green;
    m_Palette.colors[index][2] = blue;
}

void Palette_SetOutput(const PALETTE_OUTPUT output)
{
    ASSERT(output >= PALETTE_ANALOG && output <= PALETTE_LCD_NEGATIVE);
    m_Palette.output = output;
}

void Palette_BeginFade(
    PALETTE_FADE *const fade, const WAIT_CLOCK *const clock,
    const PALETTE_FADE_KIND kind, const int16_t speed)
{
    ASSERT(kind >= PALETTE_BLACK_IN && kind <= PALETTE_WHITE_OUT);
    memset(fade, 0, sizeof(*fade));
    fade->tone = m_Starts[kind];
    m_Palette.tone = fade->tone;
    fade->speed = speed;
    fade->target = m_Targets[kind];
    fade->delta = fade->target > fade->tone ? 6 : -6;
    fade->active = true;
    Wait_Next(&fade->wait, clock);
}

bool Palette_UpdateFade(PALETTE_FADE *const fade, const WAIT_CLOCK *const clock)
{
    if (!fade->active) {
        return true;
    }
    if (!Wait_IsReady(&fade->wait, clock)) {
        return false;
    }
    if (!fade->shown) {
        Palette_Show();
        fade->shown = true;
        fade->remaining = fade->speed > 0 ? fade->speed : 0;
    } else {
        fade->remaining--;
    }
    while (fade->remaining == 0) {
        const int32_t tone = fade->tone + fade->delta;
        const bool done =
            fade->delta > 0 ? tone >= fade->target : tone <= fade->target;
        fade->tone = done ? fade->target : (int16_t)tone;
        Palette_SetTone(fade->tone);
        if (done) {
            fade->active = false;
            return true;
        }
        fade->remaining = fade->speed > 0 ? fade->speed : 0;
    }
    Wait_Next(&fade->wait, clock);
    return false;
}
