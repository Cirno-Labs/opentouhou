#include "th01/display/colors.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

static COLORS_STATE m_Palette;
static COLORS m_Stage;

const COLORS_STATE *const g_Colors = &m_Palette;
const COLORS *const g_StageColors = &m_Stage;

static const COLORS m_Stock = {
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

static void M_Show(const COLORS *const colors)
{
    for (int32_t i = 0; i < 16; i++) {
        const int8_t *const color = colors->colors[i];
        Video_SetDac(
            (uint8_t)i, (uint8_t)color[0], (uint8_t)color[1],
            (uint8_t)color[2]);
    }
}

void Colors_Init(void)
{
    memset(&m_Palette, 0, sizeof(m_Palette));
    m_Palette.saved = m_Stock;
    m_Palette.tone = 100;
}

void Colors_Import(COLORS *const out, const GFX_COLOR colors[16])
{
    for (int32_t i = 0; i < 16; i++) {
        out->colors[i][0] = (int8_t)(colors[i].red >> 4);
        out->colors[i][1] = (int8_t)(colors[i].green >> 4);
        out->colors[i][2] = (int8_t)(colors[i].blue >> 4);
    }
}

void Colors_SetColor(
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

void Colors_Set(const COLORS *const colors)
{
    for (int32_t i = 0; i < 16; i++) {
        Colors_SetColor(
            i, colors->colors[i][0], colors->colors[i][1],
            colors->colors[i][2]);
    }
}

void Colors_SetGray(const int32_t value)
{
    for (int32_t i = 0; i < 16; i++) {
        Colors_SetColor(i, value, value, value);
    }
}

void Colors_SetQuiet(const COLORS *const colors)
{
    m_Palette.saved = *colors;
}

void Colors_SetResource(const COLORS *const colors)
{
    m_Palette.resource = *colors;
}

void Colors_ImportResource(const GFX_COLOR colors[16])
{
    Colors_Import(&m_Palette.resource, colors);
}

void Colors_ShowSolid(
    const int32_t red, const int32_t green, const int32_t blue)
{
    for (int32_t i = 0; i < 16; i++) {
        Video_SetDac((uint8_t)i, (uint8_t)red, (uint8_t)green, (uint8_t)blue);
    }
}

void Colors_StepTo(const COLORS *const target, const bool only_brighten)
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
    Colors_Set(&m_Palette.saved);
}

void Colors_SetTone(const int16_t requested)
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
    Colors_Set(&m_Palette.saved);
}

void Colors_ShowResource(const bool use_tone)
{
    if (use_tone) {
        Colors_SetTone((int16_t)m_Palette.tone);
    } else {
        Colors_Set(&m_Palette.resource);
    }
}

void Colors_BeginFade(COLORS_FADE *const fade, const COLORS_FADE_KIND kind)
{
    ASSERT(kind >= COLORS_FADE_BLACK_IN && kind <= COLORS_FADE_WHITE_OUT);
    *fade = (COLORS_FADE) { .kind = kind, .remaining = 16 };
    if (kind == COLORS_FADE_BLACK_OUT || kind == COLORS_FADE_WHITE_OUT) {
        fade->colors = m_Palette.saved;
    } else if (kind == COLORS_FADE_WHITE_IN) {
        for (int32_t i = 0; i < 16; i++) {
            for (int32_t c = 0; c < 3; c++) {
                fade->colors.colors[i][c] = 15;
            }
        }
    }
}

bool Colors_FadeStep(COLORS_FADE *const fade)
{
    if (fade->remaining == 0) {
        return false;
    }
    fade->remaining--;
    for (int32_t i = 0; i < 16; i++) {
        for (int32_t c = 0; c < 3; c++) {
            int32_t value = fade->colors.colors[i][c];
            const int32_t target = m_Palette.saved.colors[i][c];
            if ((fade->kind == COLORS_FADE_BLACK_IN && value < target)
                || (fade->kind == COLORS_FADE_WHITE_OUT && value < 15)) {
                value++;
            } else if (
                (fade->kind == COLORS_FADE_WHITE_IN && value > target)
                || (fade->kind == COLORS_FADE_BLACK_OUT && value > 0)) {
                value--;
            }
            fade->colors.colors[i][c] = (int8_t)value;
        }
    }
    M_Show(&fade->colors);
    return true;
}

void Colors_SetStage(const COLORS *const colors)
{
    m_Stage = *colors;
}
