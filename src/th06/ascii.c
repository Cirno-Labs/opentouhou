#include "th06/ascii.h"

#include "th06/anm.h"
#include "th06/game.h"
#include "th06/game_manager.h"
#include "th06/settings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static ASCII_TEXT m_AsciiText;
const ASCII_TEXT *const g_AsciiText = &m_AsciiText;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_DrawElem2;

static void M_AddPopup(
    ASCII_POPUP *const popup, const VEC3 pos, int32_t value,
    const uint32_t color)
{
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

static void M_SetViewport(const bool in_arena)
{
    VIEWPORT *const viewport = &g_GameManager.camera.viewport;
    viewport->x = in_arena ? (float)(uint32_t)g_GameManager.play_area.x : 0.0f;
    viewport->y = in_arena ? (float)(uint32_t)g_GameManager.play_area.y : 0.0f;
    viewport->width =
        in_arena ? (float)(uint32_t)g_GameManager.play_area.width : 640.0f;
    viewport->height =
        in_arena ? (float)(uint32_t)g_GameManager.play_area.height : 480.0f;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (g_GameManager.mode.paused == 0
        && !g_GameManager.mode.in_continue_menu) {
        for (int32_t i = 0; i < ASCII_POPUP_COUNT; i++) {
            ASCII_POPUP *const popup = &text->popups[i];
            if (!popup->active) {
                continue;
            }
            popup->pos.y -= 0.5f;
            Timer_Tick(&popup->timer);
            if (popup->timer.current > 60) {
                popup->active = false;
            }
        }
    } else if (g_GameManager.mode.paused != 0) {
        Pause_Update(&text->pause_menu);
    }
    if (g_GameManager.mode.in_continue_menu) {
        Pause_UpdateContinueMenu(&text->continue_menu);
    }
    return CHAIN_CONTINUE;
}

static void M_DrawStrings(void)
{
    ASCII_TEXT *const text = &m_AsciiText;
    bool clipped = true;
    text->glyph.shown = true;
    text->glyph.anchor = 3;
    for (int32_t i = 0; i < text->string_count; i++) {
        const ASCII_STRING *const string = &text->strings[i];
        text->glyph.pos = string->pos;
        text->glyph.scale_x = string->scale_x;
        text->glyph.scale_y = string->scale_y;
        const float advance = 14.0f * string->scale_x;
        if (clipped != string->in_arena) {
            clipped = string->in_arena;
            M_SetViewport(clipped);
        }
        for (const uint8_t *c = (const uint8_t *)string->text; *c != 0; c++) {
            if (*c == '\n') {
                text->glyph.pos.y += 16.0f * string->scale_y;
                text->glyph.pos.x = string->pos.x;
            } else if (*c == ' ') {
                text->glyph.pos.x += advance;
            } else {
                if (!string->highlight) {
                    Anm_SetSprite(&text->glyph, (int32_t)*c - 0x15);
                    text->glyph.color = string->color;
                } else {
                    Anm_SetSprite(&text->glyph, *c + 0x61);
                    text->glyph.color = COLOR_WHITE;
                }
                ANM_DRAW draw = Anm_GetScreenDraw();
                draw.view = Anm_GetScreenView(
                    g_GameManager.camera.viewport,
                    clipped ? ANM_VIEW_PLAY_AREA : ANM_VIEW_HUD);
                Anm_DrawUnrotated(&text->glyph, &draw);
                text->glyph.pos.x += advance;
            }
        }
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (g_Settings.show_fps && !text->hide_frame_rate
        && text->frame_rate[0] != '\0') {
        const uint32_t color = text->color;
        const float scale_x = text->scale_x;
        const float scale_y = text->scale_y;
        const bool highlight = text->highlight;
        const bool in_arena = text->in_arena;
        text->color = COLOR_WHITE;
        text->scale_x = 1.0f;
        text->scale_y = 1.0f;
        text->highlight = false;
        text->in_arena = false;
        Ascii_AddString((VEC3) { 512.0f, 464.0f, 0.0f }, text->frame_rate);
        text->color = color;
        text->scale_x = scale_x;
        text->scale_y = scale_y;
        text->highlight = highlight;
        text->in_arena = in_arena;
    }
    M_DrawStrings();
    for (int32_t i = 0; i < text->string_count; i++) {
        Mem_Free(text->strings[i].text);
        text->strings[i].text = nullptr;
    }
    text->string_count = 0;
    Pause_DrawPauseMenu(&text->pause_menu);
    Pause_DrawContinueMenu(&text->continue_menu);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    ASCII_TEXT *const text = arg;
    M_SetViewport(true);
    for (int32_t i = 0; i < ASCII_POPUP_COUNT; i++) {
        const ASCII_POPUP *const popup = &text->popups[i];
        if (!popup->active) {
            continue;
        }
        text->digit.pos.x = popup->pos.x - (float)(popup->digit_count << 2);
        text->digit.pos.y = popup->pos.y;
        text->digit.color = popup->color;
        for (int32_t digit = popup->digit_count - 1; digit >= 0; digit--) {
            Anm_SetSprite(&text->digit, popup->digits[digit]);
            ANM_DRAW draw = GameManager_GetDrawContext();
            draw.interpolate = true;
            draw.part = (uint32_t)digit;
            ANM_VM vm = text->digit;
            vm.presentation_generation = popup->presentation_generation;
            if (popup->digits[digit] >= 10) {
                text->digit.uv_scale_x = 0.1875f;
                text->digit.uv_scale_y = 0.03125f;
                vm.uv_scale_x = text->digit.uv_scale_x;
                vm.uv_scale_y = text->digit.uv_scale_y;
                Anm_Draw3DRounded(&vm, &draw);
                text->digit.uv_scale_x = 0.03125f;
                text->digit.uv_scale_y = 0.03125f;
            } else {
                Anm_Draw3DRounded(&vm, &draw);
            }
            text->digit.pos.x += 8.0f;
        }
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    MUST(Anm_Load(1, "data/ascii.anm", 0));
    MUST(Anm_Load(2, "data/asciis.anm", 0x77));
    MUST(Anm_Load(3, "data/capture.anm", 0x718));
    Ascii_Reset();
    return OK;
}

static void M_Deleted(void *const arg)
{
    Anm_Free(1);
    Anm_Free(2);
    Anm_Free(3);
    for (int32_t i = 0; i < m_AsciiText.string_count; i++) {
        Mem_Free(m_AsciiText.strings[i].text);
        m_AsciiText.strings[i].text = nullptr;
    }
    m_AsciiText.string_count = 0;
}

void Ascii_Reset(void)
{
    for (int32_t i = 0; i < m_AsciiText.string_count; i++) {
        Mem_Free(m_AsciiText.strings[i].text);
    }
    char frame_rate[sizeof(m_AsciiText.frame_rate)];
    memcpy(frame_rate, m_AsciiText.frame_rate, sizeof(frame_rate));
    const bool hide_frame_rate = m_AsciiText.hide_frame_rate;
    const bool capture_background = m_AsciiText.capture_background;
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    memcpy(m_AsciiText.frame_rate, frame_rate, sizeof(frame_rate));
    m_AsciiText.hide_frame_rate = hide_frame_rate;
    m_AsciiText.color = COLOR_WHITE;
    m_AsciiText.scale_x = 1.0f;
    m_AsciiText.scale_y = 1.0f;
    m_AsciiText.capture_background = capture_background;
    m_AsciiText.digit.anchor = 3;
    Anm_InitVm(&m_AsciiText.digit);
    Anm_SetSprite(&m_AsciiText.digit, 0);
    Anm_InitVm(&m_AsciiText.glyph);
    Anm_SetSprite(&m_AsciiText.glyph, 0x20);
    m_AsciiText.digit.pos.z = 0.1f;
}

void Ascii_SetFrameRate(const float rate)
{
    snprintf(
        m_AsciiText.frame_rate, sizeof(m_AsciiText.frame_rate), "%.02ffps",
        (double)rate);
}

void Ascii_SetColor(const uint32_t color)
{
    m_AsciiText.color = color;
}

void Ascii_SetHighlight(const bool highlight)
{
    m_AsciiText.highlight = highlight;
}

void Ascii_SetScale(const float x, const float y)
{
    m_AsciiText.scale_x = x;
    m_AsciiText.scale_y = y;
}

void Ascii_SetInArena(const bool in_arena)
{
    m_AsciiText.in_arena = in_arena;
}

void Ascii_HideFrameRate(const bool hide)
{
    m_AsciiText.hide_frame_rate = hide;
}

void Ascii_EnableBackgroundCapture(const bool enabled)
{
    m_AsciiText.capture_background = enabled;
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
        .in_arena = m_AsciiText.in_arena,
        .highlight = m_AsciiText.highlight,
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

void Ascii_AddPopup(const VEC3 pos, const int32_t value, const uint32_t color)
{
    if (m_AsciiText.next_popup >= ASCII_NORMAL_POPUP_COUNT) {
        m_AsciiText.next_popup = 0;
    }
    M_AddPopup(&m_AsciiText.popups[m_AsciiText.next_popup], pos, value, color);
    m_AsciiText.next_popup++;
}

void Ascii_AddPopup2(const VEC3 pos, const int32_t value, const uint32_t color)
{
    if (m_AsciiText.next_popup2
        >= ASCII_POPUP_COUNT - ASCII_NORMAL_POPUP_COUNT) {
        m_AsciiText.next_popup2 = 0;
    }
    M_AddPopup(
        &m_AsciiText.popups[ASCII_NORMAL_POPUP_COUNT + m_AsciiText.next_popup2],
        pos, value, color);
    m_AsciiText.next_popup2++;
}

RESULT Ascii_Register(void)
{
    m_AsciiText.hide_frame_rate = false;
    Chain_InitElem(&m_CalcElem, M_Update, &m_AsciiText);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, 1));
    Chain_InitElem(&m_DrawElem, M_Draw, &m_AsciiText);
    MUST(Chain_AddDraw(&m_DrawElem, 15));
    Chain_InitElem(&m_DrawElem2, M_Draw2, &m_AsciiText);
    return Chain_AddDraw(&m_DrawElem2, 10);
}

void Ascii_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}
