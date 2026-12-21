#include "th09/ascii.h"

#include "th09/anm.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/settings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "stg/chain.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define M_ASCII_SLOT 1
#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 0x22
#define M_DRAW2_PRIORITY 0x17
#define M_FRAME_RATE_PRIORITY 0x1f

#define M_DIGIT_SPRITE 0x61

static ASCII_TEXT m_AsciiText;
const ASCII_TEXT *const g_AsciiText = &m_AsciiText;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_DrawElem2;
static CHAIN_ELEM m_FrameRateElem;

// The last rate measured, which outlives the text as the original's does.
static char m_FrameRate[32];

static void M_TickPopups(ASCII_POPUP *const popups)
{
    for (int32_t i = 0; i < ASCII_POPUP_COUNT; i++) {
        ASCII_POPUP *const popup = &popups[i];
        if (!popup->active) {
            continue;
        }
        popup->pos.y -= 0.2f * GameTime_GetSpeed();
        Timer_TickAt(&popup->timer, GameTime_GetSpeed());
        if (popup->timer.current > 60) {
            popup->active = false;
        }
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (g_Session->run.paused || g_Session->run.out_of_lives
        || Session_IsHeld()) {
        return CHAIN_CONTINUE;
    }
    for (SIDE_ID side = SIDE_P1; side <= SIDE_P2; side++) {
        if (!g_Session->match.frozen[side]) {
            M_TickPopups(text->popups[side]);
        }
    }
    return CHAIN_CONTINUE;
}

static void M_DrawStrings(ASCII_TEXT *const text)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    const VIEWPORT viewport = g_Playfield->viewports[SIDE_SHARED];
    draw.view = Anm_GetScreenView(viewport, ANM_VIEW_SCREEN);
    text->glyph.shown = true;
    text->glyph.anchor = 3;
    for (int32_t i = 0; i < text->string_count; i++) {
        const ASCII_STRING *const string = &text->strings[i];
        text->glyph.pos = string->pos;
        text->glyph.scale_x = string->scale_x;
        text->glyph.scale_y = string->scale_y;
        const float advance = (float)text->glyph_width * string->scale_x;
        for (const uint8_t *c = (const uint8_t *)string->text; *c != 0; c++) {
            if (*c == '\n') {
                text->glyph.pos.y += 14.0f * string->scale_y;
                text->glyph.pos.x = string->pos.x;
            } else if (*c == ' ') {
                text->glyph.pos.x += advance;
            } else {
                Anm_SetSprite(&text->glyph, *c - 0x20);
                text->glyph.color = string->color;
                Anm_DrawUnrotated(&text->glyph, &draw);
                text->glyph.pos.x += advance;
            }
        }
    }
}

static void M_ClearStrings(ASCII_TEXT *const text)
{
    for (int32_t i = 0; i < text->string_count; i++) {
        Mem_Free(text->strings[i].text);
        text->strings[i].text = nullptr;
    }
    text->string_count = 0;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    ASCII_TEXT *const text = arg;
    M_DrawStrings(text);
    M_ClearStrings(text);
    // session: the pause and third menus draw here.
    return CHAIN_CONTINUE;
}

// Returns the alpha of a popup at pos: 0xd0, falling to 0x50 as the
// side's player comes within 64 pixels and staying there within 32.
static uint8_t M_PopupAlpha(const SIDE_ID side, const VEC3 pos)
{
    const float dx = g_Players[side].pos.x - pos.x;
    const float dy = g_Players[side].pos.y - pos.y;
    const int32_t distance_sq = (int32_t)(dx * dx + dy * dy);
    if (distance_sq > 0x1000) {
        return 0xd0;
    }
    if (distance_sq > 0x400) {
        return (uint8_t)((distance_sq - 0x400) * 0x80 / 0xc00 + 0x50);
    }
    return 0x50;
}

static void M_DrawPopups(ASCII_TEXT *const text, const SIDE_ID side)
{
    ANM_DRAW draw = Playfield_GetDraw(side);
    draw.depth_test = GFX_DEPTH_ALWAYS;
    for (int32_t i = 0; i < ASCII_POPUP_COUNT; i++) {
        const ASCII_POPUP *const popup = &text->popups[side][i];
        if (!popup->active) {
            continue;
        }
        VEC3 pos = popup->pos;
        pos.x -= (float)(popup->digit_count << 2);
        pos = Playfield_ToScreen(side, pos);
        text->digit.pos.x = pos.x;
        text->digit.pos.y = pos.y;
        text->digit.color = popup->color;
        const uint8_t alpha = M_PopupAlpha(side, popup->pos);
        for (int32_t j = popup->digit_count - 1; j >= 0; j--) {
            Anm_SetSprite(&text->digit, popup->digits[j] + M_DIGIT_SPRITE);
            Anm_SetAlpha(&text->digit, alpha);
            ANM_VM vm = text->digit;
            vm.presentation_generation = popup->presentation_generation;
            draw.part = (uint32_t)j;
            Anm_DrawUnrotated(&vm, &draw);
            text->digit.pos.x += 8.0f;
        }
    }
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    ASCII_TEXT *const text = arg;
    M_DrawPopups(text, SIDE_P1);
    M_DrawPopups(text, SIDE_P2);
    return CHAIN_CONTINUE;
}

// Queues the rate in the current style while a match plays.
static CHAIN_STATUS M_DrawFrameRate(void *const arg)
{
    if (g_Settings->show_fps && g_Session->run.playing
        && m_FrameRate[0] != '\0') {
        Ascii_AddString((VEC3) { 280.0f, 466.0f, 0.0f }, m_FrameRate);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    MUST(Anm_Load(M_ASCII_SLOT, "ascii.anm", 0));
    MUST(Anm_Load(ASCII_CAPTURE_SLOT, "capture.anm", ASCII_CAPTURE_SPRITE));
    Ascii_Reset();
    return OK;
}

static void M_Deleted(void *const arg)
{
    Anm_Free(M_ASCII_SLOT);
    Anm_Free(ASCII_CAPTURE_SLOT);
    M_ClearStrings(&m_AsciiText);
}

void Ascii_Reset(void)
{
    ASCII_TEXT *const text = &m_AsciiText;
    M_ClearStrings(text);
    memset(&text->digit, 0, sizeof(text->digit));
    memset(&text->glyph, 0, sizeof(text->glyph));
    memset(text->strings, 0, sizeof(text->strings));
    // The original clears P1's popups only.
    memset(text->popups[SIDE_P1], 0, sizeof(text->popups[SIDE_P1]));
    text->next_popup = 0;
    text->color = COLOR_WHITE;
    text->scale_x = 1.0f;
    text->scale_y = 1.0f;
    Anm_ResetVm(&text->digit);
    Anm_SetSprite(&text->digit, M_DIGIT_SPRITE);
    Anm_ResetVm(&text->glyph);
    Anm_SetSprite(&text->glyph, 0x20);
    text->digit.pos.z = 0.1f;
    text->glyph_width = 9;
}

void Ascii_ClearPopups(void)
{
    memset(m_AsciiText.popups, 0, sizeof(m_AsciiText.popups));
}

void Ascii_SetFrameRate(const float rate)
{
    snprintf(m_FrameRate, sizeof(m_FrameRate), "%.02ffps", (double)rate);
}

void Ascii_SetColor(const uint32_t color)
{
    m_AsciiText.color = color;
}

void Ascii_SetAlpha(const uint8_t alpha)
{
    m_AsciiText.color = (m_AsciiText.color & 0xffffffu) | (uint32_t)alpha << 24;
}

void Ascii_SetScale(const float x, const float y)
{
    m_AsciiText.scale_x = x;
    m_AsciiText.scale_y = y;
}

void Ascii_SetGlyphWidth(const int32_t width)
{
    m_AsciiText.glyph_width = width;
}

void Ascii_AddString(const VEC3 pos, const char *const text)
{
    if (m_AsciiText.string_count >= ASCII_STRING_COUNT) {
        return;
    }
    ASCII_STRING *const string =
        &m_AsciiText.strings[m_AsciiText.string_count++];
    *string = (ASCII_STRING) {
        .text = Str_Dup(text),
        .pos = pos,
        .color = m_AsciiText.color,
        .scale_x = m_AsciiText.scale_x,
        .scale_y = m_AsciiText.scale_y,
    };
}

void Ascii_AddFormat(const VEC3 pos, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    char *const text = Str_FormatV(format, args);
    va_end(args);
    Ascii_AddString(pos, text);
    Mem_Free(text);
}

void Ascii_AddPopup(
    const SIDE_ID side, const VEC3 pos, int32_t value, const uint32_t color)
{
    ASSERT(side < SIDE_SHARED);
    if (m_AsciiText.next_popup >= ASCII_POPUP_COUNT) {
        m_AsciiText.next_popup = 0;
    }
    ASCII_POPUP *const popup =
        &m_AsciiText.popups[side][m_AsciiText.next_popup++];
    popup->active = true;
    Anm_RenewPresentation(&m_AsciiText.digit);
    popup->presentation_generation = m_AsciiText.digit.presentation_generation;
    uint8_t count = 0;
    if (value >= 0) {
        while (value != 0) {
            popup->digits[count++] = (uint8_t)(value % 10);
            value /= 10;
        }
    } else {
        popup->digits[count++] = 10;
    }
    if (count == 0) {
        popup->digits[count++] = 0;
    }
    popup->digit_count = count;
    popup->color = color;
    Timer_Set(&popup->timer, 0);
    popup->pos = pos;
}

RESULT Ascii_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Update, &m_AsciiText);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &m_AsciiText);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_DrawElem2, M_Draw2, &m_AsciiText);
    MUST(Chain_AddDraw(&m_DrawElem2, M_DRAW2_PRIORITY));
    Chain_InitElem(&m_FrameRateElem, M_DrawFrameRate, nullptr);
    return Chain_AddDraw(&m_FrameRateElem, M_FRAME_RATE_PRIORITY);
}
