#include "th095/ascii.h"

#include "th095/render.h"

#include "core/base/color.h"
#include "stg/chain.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 1
#define M_LATE_DRAW_PRIORITY 21
#define M_FPS_DRAW_PRIORITY 23
#define M_DRAW_PRIORITY 28
#define M_FIRST_GLYPH 32 // the sprite that sizes every glyph
#define M_GLYPH_ADVANCE 9.0f
#define M_LINE_HEIGHT 14.0f
#define M_FPS_LOW 30.0f
#define M_FPS_FAIR 40.0f

static ASCII_TEXT m_Text;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_LateDrawElem;
static CHAIN_ELEM m_FpsDrawElem;
static CHAIN_ELEM m_DrawElem;
static const VEC3 m_FpsPos = { 288.0f, 0.0f, 0.0f };

const ASCII_TEXT *const g_AsciiText = &m_Text;

// Counts nothing while a photo is being captured.
static CHAIN_STATUS M_Calc(void *const arg)
{
    if (Anm_IsPhotoCapturing()) {
        return CHAIN_CONTINUE;
    }
    m_Text.string_count = 0;
    m_Text.late_string_count = 0;
    m_Text.update_count++;
    return CHAIN_CONTINUE;
}

// Draws count strings; with late set, the glyphs of scaled ones are not
// rounded to pixels.
static void M_DrawStrings(
    const ASCII_STRING *const strings, const int32_t count, const bool late)
{
    const ANM_FILE *const file = Anm_GetFile(ASCII_SLOT);
    if (file == nullptr) {
        return;
    }
    ANM_VM *const glyph = &m_Text.glyph;
    glyph->visible = true;
    glyph->anchor_x = ANM_ANCHOR_START;
    glyph->anchor_y = ANM_ANCHOR_START;
    bool in_play_area = true;
    for (int32_t i = 0; i < count; i++) {
        const ASCII_STRING *const string = &strings[i];
        glyph->pos = string->pos;
        glyph->scale_x = string->scale_x;
        glyph->scale_y = string->scale_y;
        const float advance = M_GLYPH_ADVANCE * string->scale_x;
        if (in_play_area != string->in_play_area) {
            in_play_area = string->in_play_area;
            Render_Select(
                in_play_area ? RENDER_STAGE_PLAY_AREA : RENDER_STAGE_SCREEN);
        }
        const bool round = !late || glyph->scale_x == 1.0f;
        glyph->draw_mode =
            round ? ANM_DRAW_MODE_UNROTATED : ANM_DRAW_MODE_UNROTATED_NO_ROUND;
        for (const char *c = string->text; *c != '\0'; c++) {
            if (*c == '\n') {
                glyph->pos.y += M_LINE_HEIGHT * string->scale_y;
                glyph->pos.x = string->pos.x;
                continue;
            }
            const int32_t sprite = (uint8_t)*c - ' ';
            if (*c != ' ' && sprite < file->sprite_count) {
                // The glyph keeps the first glyph's size.
                glyph->sprite_data = &file->sprites[sprite];
                glyph->color = string->color;
                Anm_DrawSprite(glyph, Render_GetDraw());
            }
            glyph->pos.x += advance;
        }
    }
    if (in_play_area) {
        Render_Select(RENDER_STAGE_SCREEN);
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_DrawStrings(m_Text.strings, m_Text.string_count, false);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_LateDraw(void *const arg)
{
    if (m_Text.hides_late_strings) {
        return CHAIN_CONTINUE;
    }
    M_DrawStrings(m_Text.late_strings, m_Text.late_string_count, true);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawFps(void *const arg)
{
    if (!m_Text.shows_frame_rate) {
        return CHAIN_CONTINUE;
    }
    const float rate = m_Text.frame_rate;
    if (rate < M_FPS_LOW) {
        m_Text.color = COLOR_ARGB(0xff, 0x50, 0x50, 0xff);
    } else if (rate < M_FPS_FAIR) {
        m_Text.color = COLOR_ARGB(0xff, 0xa0, 0xa0, 0xff);
    } else {
        m_Text.color = COLOR_WHITE;
    }
    Ascii_AddFormat(m_FpsPos, "%2.1ffps", (double)rate);
    m_Text.color = COLOR_WHITE;
    return CHAIN_CONTINUE;
}

RESULT Ascii_Register(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    MUST(Anm_LoadCached(ASCII_SLOT, "ascii.anm"));
    MUST(Anm_LoadCached(ASCII_CAPTURE_SLOT, "capture.anm"));
    Anm_InitVm(&m_Text.glyph);
    Anm_SetSpriteFrom(&m_Text.glyph, ASCII_SLOT, M_FIRST_GLYPH);
    m_Text.color = COLOR_WHITE;
    m_Text.scale_x = 1.0f;
    m_Text.scale_y = 1.0f;
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_LateDrawElem, M_LateDraw, nullptr);
    MUST(Chain_AddDraw(&m_LateDrawElem, M_LATE_DRAW_PRIORITY));
    Chain_InitElem(&m_FpsDrawElem, M_DrawFps, nullptr);
    MUST(Chain_AddDraw(&m_FpsDrawElem, M_FPS_DRAW_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Ascii_ResetUpdateCount(void)
{
    m_Text.update_count = 0;
}

void Ascii_SetColor(const uint32_t color)
{
    m_Text.color = color;
}

void Ascii_SetScale(const float x, const float y)
{
    m_Text.scale_x = x;
    m_Text.scale_y = y;
}

void Ascii_SetInPlayArea(const bool in_play_area)
{
    m_Text.in_play_area = in_play_area;
}

void Ascii_SetFrameRate(const float rate)
{
    m_Text.frame_rate = rate;
    m_Text.shows_frame_rate = true;
}

static void M_Queue(
    ASCII_STRING *const strings, int32_t *const count, const int32_t max,
    const VEC3 pos, const char *const text)
{
    if (*count >= max) {
        return;
    }
    ASCII_STRING *const string = &strings[(*count)++];
    snprintf(string->text, sizeof(string->text), "%s", text);
    string->pos = pos;
    string->color = m_Text.color;
    string->scale_x = m_Text.scale_x;
    string->scale_y = m_Text.scale_y;
    string->in_play_area = m_Text.in_play_area;
}

void Ascii_HideLateStrings(const bool hidden)
{
    m_Text.hides_late_strings = hidden;
}

void Ascii_AddString(const VEC3 pos, const char *const text)
{
    M_Queue(
        m_Text.strings, &m_Text.string_count, ASCII_STRING_COUNT, pos, text);
}

void Ascii_AddFormat(const VEC3 pos, const char *const format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    Ascii_AddString(pos, buffer);
}

void Ascii_AddLateString(const VEC3 pos, const char *const text)
{
    M_Queue(
        m_Text.late_strings, &m_Text.late_string_count, ASCII_LATE_STRING_COUNT,
        pos, text);
}

void Ascii_AddLateFormat(const VEC3 pos, const char *const format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    Ascii_AddLateString(pos, buffer);
}
