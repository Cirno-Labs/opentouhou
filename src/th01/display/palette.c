#include "th01/display/palette.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

static PALETTE_STATE m_Palette;
static PALETTE m_Stage;

const PALETTE_STATE *const g_Palette = &m_Palette;
const PALETTE *const g_StagePalette = &m_Stage;

static const PALETTE m_Stock = {
    .colors = {
        { 0, 0, 0 },
        { 0, 0, 15 },
        { 0, 15, 0 },
        { 0, 15, 15 },
        { 15, 0, 0 },
        { 15, 0, 15 },
        { 15, 15, 0 },
        { 15, 15, 15 },
        { 8, 8, 8 },
        { 0, 0, 10 },
        { 0, 10, 0 },
        { 0, 10, 10 },
        { 10, 0, 0 },
        { 10, 0, 10 },
        { 10, 10, 0 },
        { 12, 12, 12 },
    },
};

static int32_t M_Clamp(const int32_t value, const int32_t maximum)
{
    return CLAMP(value, 0, maximum);
}

static void M_Show(const PALETTE *const colors)
{
    for (int32_t i = 0; i < 16; i++) {
        const int8_t *const color = colors->colors[i];
        Video_SetDac(
            (uint8_t)i, (uint8_t)color[0], (uint8_t)color[1],
            (uint8_t)color[2]);
    }
}

void Palette_Init(void)
{
    memset(&m_Palette, 0, sizeof(m_Palette));
    m_Palette.saved = m_Stock;
    m_Palette.tone = 100;
}

void Palette_Import(PALETTE *const out, const GFX_COLOR colors[16])
{
    for (int32_t i = 0; i < 16; i++) {
        out->colors[i][0] = (int8_t)(colors[i].red >> 4);
        out->colors[i][1] = (int8_t)(colors[i].green >> 4);
        out->colors[i][2] = (int8_t)(colors[i].blue >> 4);
    }
}

void Palette_SetColor(
    const int32_t index, const int32_t red, const int32_t green,
    const int32_t blue)
{
    ASSERT(index >= 0 && index < 16);
    m_Palette.saved.colors[index][0] = (int8_t)M_Clamp(red, 15);
    m_Palette.saved.colors[index][1] = (int8_t)M_Clamp(green, 15);
    m_Palette.saved.colors[index][2] = (int8_t)M_Clamp(blue, 15);
    const int8_t *const color = m_Palette.saved.colors[index];
    Video_SetDac(
        (uint8_t)index, (uint8_t)color[0], (uint8_t)color[1],
        (uint8_t)color[2]);
}

void Palette_Set(const PALETTE *const colors)
{
    for (int32_t i = 0; i < 16; i++) {
        Palette_SetColor(
            i, colors->colors[i][0], colors->colors[i][1],
            colors->colors[i][2]);
    }
}

void Palette_SetGray(const int32_t value)
{
    for (int32_t i = 0; i < 16; i++) {
        Palette_SetColor(i, value, value, value);
    }
}

void Palette_SetQuiet(const PALETTE *const colors)
{
    m_Palette.saved = *colors;
}

void Palette_SetResource(const PALETTE *const colors)
{
    m_Palette.resource = *colors;
}

void Palette_ImportResource(const GFX_COLOR colors[16])
{
    Palette_Import(&m_Palette.resource, colors);
}

void Palette_ShowSolid(
    const int32_t red, const int32_t green, const int32_t blue)
{
    for (int32_t i = 0; i < 16; i++) {
        Video_SetDac((uint8_t)i, (uint8_t)red, (uint8_t)green, (uint8_t)blue);
    }
}

void Palette_StepTo(const PALETTE *const target, const bool only_brighten)
{
    for (int32_t i = 0; i < 16; i++) {
        for (int32_t c = 0; c < 3; c++) {
            int32_t value = m_Palette.saved.colors[i][c];
            if (value < target->colors[i][c]) {
                value++;
            } else if (!only_brighten && value > target->colors[i][c]) {
                value--;
            }
            m_Palette.saved.colors[i][c] = (int8_t)value;
        }
    }
    Palette_Set(&m_Palette.saved);
}

void Palette_SetTone(const int16_t requested)
{
    const int32_t tone = M_Clamp(requested, 200);
    for (int32_t i = 1; i < 16; i++) {
        for (int32_t c = 0; c < 3; c++) {
            const int32_t value = m_Palette.resource.colors[i][c];
            const int32_t result = tone > 100
                ? value + (15 - value) * (tone - 100) / 100
                : value - value * (100 - tone) / 100;
            m_Palette.saved.colors[i][c] = (int8_t)result;
        }
    }
    m_Palette.tone = tone;
    Palette_Set(&m_Palette.saved);
}

void Palette_ShowResource(const bool use_tone)
{
    if (use_tone) {
        Palette_SetTone((int16_t)m_Palette.tone);
    } else {
        Palette_Set(&m_Palette.resource);
    }
}

void Palette_BeginFade(PALETTE_FADE *const fade, const PALETTE_FADE_KIND kind)
{
    ASSERT(kind >= PALETTE_FADE_BLACK_IN && kind <= PALETTE_FADE_WHITE_OUT);
    *fade = (PALETTE_FADE) { .kind = kind, .remaining = 16 };
    if (kind == PALETTE_FADE_BLACK_OUT || kind == PALETTE_FADE_WHITE_OUT) {
        fade->colors = m_Palette.saved;
    } else if (kind == PALETTE_FADE_WHITE_IN) {
        for (int32_t i = 0; i < 16; i++) {
            for (int32_t c = 0; c < 3; c++) {
                fade->colors.colors[i][c] = 15;
            }
        }
    }
}

bool Palette_FadeStep(PALETTE_FADE *const fade)
{
    if (fade->remaining == 0) {
        return false;
    }
    fade->remaining--;
    for (int32_t i = 0; i < 16; i++) {
        for (int32_t c = 0; c < 3; c++) {
            int32_t value = fade->colors.colors[i][c];
            const int32_t target = m_Palette.saved.colors[i][c];
            if ((fade->kind == PALETTE_FADE_BLACK_IN && value < target)
                || (fade->kind == PALETTE_FADE_WHITE_OUT && value < 15)) {
                value++;
            } else if (
                (fade->kind == PALETTE_FADE_WHITE_IN && value > target)
                || (fade->kind == PALETTE_FADE_BLACK_OUT && value > 0)) {
                value--;
            }
            fade->colors.colors[i][c] = (int8_t)value;
        }
    }
    M_Show(&fade->colors);
    return true;
}

void Palette_SetStage(const PALETTE *const colors)
{
    m_Stage = *colors;
}
