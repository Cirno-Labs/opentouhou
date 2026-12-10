#include "pc98/zun/palette.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

static PALETTE_STATE m_Palette;
static PALETTE_SET_DAC *m_SetDac;

const PALETTE_STATE *const g_Palette = &m_Palette;

static uint8_t M_Component(
    const uint8_t nibble, const int32_t factor, const uint8_t invert)
{
    return (uint8_t)(((nibble ^ invert) * factor / 100) ^ invert);
}

static uint8_t M_MonochromeLevel(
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

void Palette_Bind(PALETTE_SET_DAC *const set_dac)
{
    ASSERT(set_dac != nullptr);
    m_SetDac = set_dac;
    Palette_Reset();
}

void Palette_Reset(void)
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

RESULT Palette_LoadFile(
    VFS *const files, const char *const path, GFX_COLOR out[16])
{
    READER reader = {};
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    uint8_t bytes[48] = {};
    const bool size_matches = Reader_Remaining(&reader) == sizeof(bytes);
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(!size_matches, "Palette requires 48 bytes");
    for (size_t i = 0; i < sizeof(bytes); i++) {
        FAIL_IF(bytes[i] > 15, "Palette channel outside four-bit range");
    }
    for (size_t i = 0; i < 16; i++) {
        out[i] = (GFX_COLOR) {
            bytes[i * 3] * 17,
            bytes[i * 3 + 1] * 17,
            bytes[i * 3 + 2] * 17,
            255,
        };
    }
    return OK;
}

void Palette_Show(void)
{
    const int32_t tone = CLAMP(m_Palette.tone, 0, 200);
    const uint8_t invert = tone > 100 ? 15 : 0;
    const int32_t factor = tone > 100 ? 200 - tone : tone;
    const uint8_t polarity =
        m_Palette.output == PALETTE_MONOCHROME_INVERTED ? 255 : 0;
    for (uint8_t i = 0; i < 16; i++) {
        const uint8_t *const color = m_Palette.colors[i];
        if (m_Palette.output == PALETTE_ANALOG) {
            m_SetDac(
                i, M_Component(color[0] >> 4, factor, invert),
                M_Component(color[1] >> 4, factor, invert),
                M_Component(color[2] >> 4, factor, invert));
            continue;
        }
        const uint8_t level =
            M_MonochromeLevel(color, factor, invert) ^ polarity;
        m_SetDac(
            i, (level & 2) != 0 ? 15 : 0, (level & 4) != 0 ? 15 : 0,
            (level & 1) != 0 ? 15 : 0);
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
    ASSERT(output >= PALETTE_ANALOG && output <= PALETTE_MONOCHROME_INVERTED);
    m_Palette.output = output;
}

void Palette_BeginFade(
    PALETTE_FADE *const fade, const PALETTE_FADE_KIND kind, const int16_t speed)
{
    ASSERT(kind >= PALETTE_FADE_FROM_BLACK && kind <= PALETTE_FADE_TO_WHITE);
    const int16_t starts[] = { 0, 100, 200, 100 };
    const int16_t targets[] = { 100, 0, 100, 200 };
    memset(fade, 0, sizeof(*fade));
    m_Palette.tone = starts[kind];
    fade->speed = speed;
    fade->target = targets[kind];
    fade->delta = fade->target > m_Palette.tone ? 6 : -6;
    fade->wait = 1;
    fade->active = true;
}

bool Palette_FadeVSync(PALETTE_FADE *const fade)
{
    if (!fade->active) {
        return true;
    }
    fade->wait--;
    if (fade->wait != 0) {
        return false;
    }
    do {
        if (fade->shown) {
            const int32_t tone = m_Palette.tone + fade->delta;
            const bool done =
                fade->delta > 0 ? tone >= fade->target : tone <= fade->target;
            m_Palette.tone = done ? fade->target : (int16_t)tone;
            fade->active = !done;
        }
        Palette_Show();
        fade->shown = true;
        if (fade->active && fade->speed > 0) {
            fade->wait = fade->speed;
            return false;
        }
    } while (fade->active);
    return true;
}
