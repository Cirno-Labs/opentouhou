#include "th07/ascii.h"

#include "th07/anm.h"
#include "th07/game_manager.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/settings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <math.h>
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
    popup->pos.x += g_GameManager.play_area.x;
    popup->pos.y += g_GameManager.play_area.y;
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

static ANM_DRAW M_ScreenDraw(const ANM_VIEW view)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(g_GameManager.camera.viewport, view);
    return draw;
}

static void M_SetRgb(
    ANM_VM *const vm, const uint8_t red, const uint8_t green,
    const uint8_t blue)
{
    vm->color = (vm->color & 0xff000000u) | (uint32_t)red << 16
        | (uint32_t)green << 8 | blue;
}

static void M_RunScripts(ASCII_TEXT *const text)
{
    Anm_Step(&text->summary);
    Anm_Step(&text->summary_digit);
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        Anm_Step(&text->boss_markers[i]);
    }
    Anm_Step(&text->summary_bomb_icon);
}

static void M_StartScripts(ASCII_TEXT *const text)
{
    Anm_StartScript(&text->summary, 4);
    Anm_StartScript(&text->summary_digit, 3);
    Anm_StartScript(&text->summary_bomb_icon, 5);
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        Anm_StartScript(&text->boss_markers[i], 6);
    }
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
            popup->pos.y -= 0.5f * GameTime_Step();
            Timer_TickAt(&popup->timer, GameTime_Step());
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
    M_RunScripts(text);
    if (g_GameManager.mode.in_demo) {
        if (text->demo_icon.script_index == 0) {
            Anm_StartScript(&text->demo_icon, 7);
        }
        Anm_Step(&text->demo_icon);
    } else {
        text->demo_icon.script_index = 0;
    }
    return CHAIN_CONTINUE;
}

static void M_DrawBossMarkers(ASCII_TEXT *const text, const ANM_DRAW *draw)
{
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        ANM_VM *const marker = &text->boss_markers[i];
        if (marker->pos.x < 56.0f || marker->pos.x > 392.0f) {
            continue;
        }
        const float distance = fabsf(marker->pos.x - 32.0f - g_Player.pos.x);
        if (distance < 64.0f) {
            Anm_SetAlpha(
                marker, (uint8_t)X87_Ftol(distance * 128.0f / 64.0f + 48.0f));
        } else {
            Anm_SetAlpha(marker, 0xb0);
        }
        if (text->boss_marker_blue[i]) {
            Anm_SetAlpha(marker, 0x80);
            M_SetRgb(marker, 0x40, 0x40, 0xff);
        } else {
            M_SetRgb(marker, 0xff, 0xff, 0xff);
        }
        ANM_DRAW marker_draw = *draw;
        marker_draw.interpolate = true;
        Anm_DrawUnrotated(marker, &marker_draw);
    }
}

static void M_DrawStrings(ASCII_TEXT *const text)
{
    bool clipped = true;
    text->glyph.shown = true;
    text->glyph.anchor = 3;
    for (int32_t i = 0; i < text->string_count; i++) {
        const ASCII_STRING *const string = &text->strings[i];
        text->glyph.pos = string->pos;
        text->glyph.scale_x = string->scale_y;
        text->glyph.scale_y = string->scale_x;
        const float advance = (float)text->glyph_width * string->scale_y;
        if (clipped != string->in_arena) {
            clipped = string->in_arena;
            M_SetViewport(clipped);
        }
        const ANM_DRAW draw =
            M_ScreenDraw(clipped ? ANM_VIEW_PLAY_AREA : ANM_VIEW_HUD);
        for (const uint8_t *c = (const uint8_t *)string->text; *c != 0; c++) {
            if (*c == '\n') {
                text->glyph.pos.y += 16.0f * string->scale_x;
                text->glyph.pos.x = string->pos.x;
            } else if (*c == ' ') {
                text->glyph.pos.x += advance;
            } else {
                if (!string->highlight) {
                    Anm_SetSprite(&text->glyph, *c - 1);
                    text->glyph.color = string->color;
                } else {
                    Anm_SetSprite(&text->glyph, *c + 0x7c);
                    text->glyph.color = COLOR_WHITE;
                }
                Anm_DrawUnrotated(&text->glyph, &draw);
                text->glyph.pos.x += advance;
            }
        }
    }
    const ANM_DRAW draw =
        M_ScreenDraw(clipped ? ANM_VIEW_PLAY_AREA : ANM_VIEW_HUD);
    M_DrawBossMarkers(text, &draw);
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
        if (g_GameManager.mode.in_replay && g_GameManager.mode.playing) {
            text->color = g_GameManager.mode.replay_fps_warning
                ? COLOR_ARGB(0xff, 0xff, 0x40, 0x40)
                : COLOR_ARGB(0xff, 0xff, 0xff, 0xd0);
            Ascii_AddString((VEC3) { 384.0f, 448.0f, 0.0f }, text->replay_rate);
        }
        text->color = color;
        text->scale_x = scale_x;
        text->scale_y = scale_y;
        text->highlight = highlight;
        text->in_arena = in_arena;
    }
    M_DrawStrings(text);
    for (int32_t i = 0; i < text->string_count; i++) {
        Mem_Free(text->strings[i].text);
        text->strings[i].text = nullptr;
    }
    text->string_count = 0;
    Pause_DrawPauseMenu(&text->pause_menu);
    Pause_DrawContinueMenu(&text->continue_menu);
    if (text->demo_icon.script_index != 0) {
        ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
        draw.interpolate = true;
        Anm_DrawUnrotated(&text->demo_icon, &draw);
    }
    return CHAIN_CONTINUE;
}

static uint8_t M_PopupAlpha(const ASCII_POPUP *const popup)
{
    const float dx = g_Player.pos.x - popup->pos.x;
    const float dy = g_Player.pos.y - popup->pos.y;
    const int32_t distance = X87_Ftol(dx * dx + dy * dy);
    if (distance > 0x1000) {
        return 0xd0;
    }
    if (distance > 0x400) {
        return (uint8_t)((distance - 0x400) * 0x80 / 0xc00 + 0x50);
    }
    return 0x50;
}

static void M_DrawPopup(
    ASCII_TEXT *const text, const ASCII_POPUP *const popup, ANM_DRAW *draw)
{
    text->digit.pos.x = popup->pos.x - (float)(popup->digit_count << 2);
    text->digit.pos.y = popup->pos.y;
    text->digit.color = popup->color;
    const uint8_t alpha = M_PopupAlpha(popup);
    for (int32_t i = popup->digit_count - 1; i >= 0; i--) {
        const uint8_t digit = popup->digits[i];
        if (popup->timer.current < 52 || digit == 10) {
            Anm_SetSprite(&text->digit, digit);
        } else if (popup->timer.current < 56) {
            Anm_SetSprite(&text->digit, digit + 0xb);
        } else {
            Anm_SetSprite(&text->digit, digit + 0x15);
        }
        Anm_SetAlpha(&text->digit, alpha);
        ANM_VM vm = text->digit;
        vm.presentation_generation = popup->presentation_generation;
        draw->part = (uint32_t)i;
        Anm_DrawUnrotated(&vm, draw);
        text->digit.pos.x += 8.0f;
    }
}

// Draws count digits of value from the place of div, leading zeros
// blank, step pixels apart.
static void M_DrawSummaryNumber(
    ASCII_TEXT *const text, int32_t value, int32_t div, const int32_t count,
    const float step, ANM_DRAW *const draw)
{
    bool nonzero = false;
    for (int32_t i = 0; i < count; i++, div /= 10) {
        const int32_t digit = value / div;
        value = value % div;
        if (digit != 0) {
            nonzero = true;
        }
        if (nonzero || div == 1) {
            Anm_SetSprite(&text->summary_digit, digit + 0x84);
            Anm_DrawUnrotated(&text->summary_digit, draw);
            draw->part++;
        }
        text->summary_digit.pos.x += step;
    }
}

static void M_DrawSummary(ASCII_TEXT *const text, ANM_DRAW *const draw)
{
    ANM_VM *const digit = &text->summary_digit;
    const int32_t offset = g_GameManager.cherry.offset;
    draw->part = 0;
    Anm_DrawUnrotated(&text->summary, draw);
    draw->part++;
    digit->pos.x = text->summary.pos.x + 40.0f + 6.0f;
    digit->pos.y = text->summary.pos.y + 11.0f;
    digit->pos.z = text->summary.pos.z;
    Anm_SetAlpha(digit, (uint8_t)(text->summary.color >> 24));
    const int32_t cherry = g_GameManager.cherry.value - offset;
    if (g_GameManager.cherry.value >= g_GameManager.cherry.max) {
        M_SetRgb(digit, 0xff, 0xd0, 0x80);
    } else if (cherry >= 50000) {
        M_SetRgb(digit, 0xff, 0xff, 0x80);
    } else {
        M_SetRgb(digit, 0xff, 0xff, 0xff);
    }
    M_DrawSummaryNumber(text, cherry, 100000, 6, 7.0f, draw);

    const int32_t max = g_GameManager.cherry.max - offset;
    M_SetRgb(digit, 0xf0, 0xd0, 0xe0);
    digit->pos.x += 9.0f;
    if (max < 1000000) {
        M_DrawSummaryNumber(text, max, 100000, 6, 7.0f, draw);
    } else {
        M_DrawSummaryNumber(text, max, 1000000, 7, 7.0f, draw);
    }
    digit->scale_x = 1.0f;
    digit->scale_y = 1.0f;

    digit->pos.x = text->summary.pos.x + 40.0f + 6.0f + 7.0f;
    digit->pos.y = text->summary.pos.y + 2.0f;
    const int32_t plus = g_GameManager.cherry.plus - offset;
    float step;
    if (g_Player.border_state != PLAYER_BORDER_NONE) {
        int32_t pulse = plus % 4000;
        if (pulse >= 2000) {
            pulse = 4000 - pulse;
        }
        const uint8_t level =
            (uint8_t)(plus * 0xc0 / 50000 + pulse * 0x40 / 2000);
        M_SetRgb(digit, 0xff, level, level);
        digit->scale_x = 1.41f;
        digit->scale_y = 1.41f;
        step = 10.0f;
        digit->pos.x += 2.0f;
        digit->pos.y -= 2.0f;
    } else {
        M_SetRgb(digit, 0xc0, 0x80, 0xb0);
        step = 7.0f;
    }
    M_DrawSummaryNumber(text, plus, 10000, 5, step, draw);
    digit->scale_x = 1.0f;
    digit->scale_y = 1.0f;
    if (g_Player.border_state == PLAYER_BORDER_RUNNING) {
        text->summary_bomb_icon.pos = text->summary.pos;
        text->summary_bomb_icon.pos.x += 24.0f;
        text->summary_bomb_icon.pos.y += 8.0f;
        text->summary_bomb_icon.color = text->summary.color;
        Anm_DrawUnrotated(&text->summary_bomb_icon, draw);
    }
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    ASCII_TEXT *const text = arg;
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    draw.depth_test = GFX_DEPTH_ALWAYS;
    draw.interpolate = true;
    for (int32_t i = 0; i < ASCII_POPUP_COUNT; i++) {
        const ASCII_POPUP *const popup = &text->popups[i];
        if (popup->active) {
            M_DrawPopup(text, popup, &draw);
        }
    }
    if (text->summary.shown) {
        M_DrawSummary(text, &draw);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    const bool capture_background = m_AsciiText.capture_background;
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    m_AsciiText.capture_background = capture_background;
    MUST(Anm_Load(1, "data/ascii.anm", 0));
    MUST(Anm_Load(4, "data/capture.anm", 0x724));
    Ascii_Reset();
    M_StartScripts(&m_AsciiText);
    return OK;
}

static void M_Deleted(void *const arg)
{
    Anm_Free(1);
    Anm_Free(2);
    Anm_Free(4);
    Anm_Free(3);
    for (int32_t i = 0; i < m_AsciiText.string_count; i++) {
        Mem_Free(m_AsciiText.strings[i].text);
        m_AsciiText.strings[i].text = nullptr;
    }
    m_AsciiText.string_count = 0;
}

void Ascii_Reset(void)
{
    ASCII_TEXT *const text = &m_AsciiText;
    for (int32_t i = 0; i < text->string_count; i++) {
        Mem_Free(text->strings[i].text);
    }
    text->digit = (ANM_VM) {};
    text->glyph = (ANM_VM) {};
    for (int32_t i = 0; i < ASCII_STRING_COUNT; i++) {
        text->strings[i] = (ASCII_STRING) {};
    }
    text->pause_menu = (PAUSE_MENU) {};
    text->continue_menu = (PAUSE_CONTINUE_MENU) {};
    for (int32_t i = 0; i < ASCII_POPUP_COUNT; i++) {
        text->popups[i] = (ASCII_POPUP) {};
    }
    text->string_count = 0;
    text->in_arena = false;
    text->highlight = false;
    text->next_popup = 0;
    text->next_popup2 = 0;
    text->color = COLOR_WHITE;
    text->scale_x = 1.0f;
    text->scale_y = 1.0f;
    // Retail anchors digit here, then InitVm clears the anchor again.
    Anm_InitVm(&text->digit);
    Anm_SetSprite(&text->digit, 0);
    Anm_InitVm(&text->glyph);
    Anm_SetSprite(&text->glyph, 0x20);
    text->digit.pos.z = 0.1f;
    text->glyph_width = 14;
    Ascii_SetSummaryInterrupt(text->summary_interrupt);
}

void Ascii_SetFrameRate(const float rate)
{
    snprintf(
        m_AsciiText.frame_rate, sizeof(m_AsciiText.frame_rate), "%.02ffps",
        (double)rate);
    snprintf(
        m_AsciiText.replay_rate, sizeof(m_AsciiText.replay_rate), "%2d",
        (int)g_GameManager.mode.replay_fps);
}

void Ascii_SetColor(const uint32_t color)
{
    m_AsciiText.color = color;
}

void Ascii_SetHighlight(const bool highlight)
{
    m_AsciiText.highlight = highlight;
}

void Ascii_SetSummaryInterrupt(const int16_t interrupt)
{
    m_AsciiText.summary.pending_interrupt = interrupt;
    m_AsciiText.summary_interrupt = interrupt;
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

void Ascii_SetInArena(const bool in_arena)
{
    m_AsciiText.in_arena = in_arena;
}

void Ascii_HideFrameRate(const bool hide)
{
    m_AsciiText.hide_frame_rate = hide;
}

void Ascii_MoveBossMarker(const int32_t index, const VEC3 pos)
{
    m_AsciiText.boss_markers[index].pos = pos;
}

void Ascii_ColorBossMarker(const int32_t index, const bool blue)
{
    m_AsciiText.boss_marker_blue[index] = blue;
}

void Ascii_InterruptBossMarker(const int32_t index, const int16_t interrupt)
{
    m_AsciiText.boss_markers[index].pending_interrupt = interrupt;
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
    MUST(Chain_AddDraw(&m_DrawElem, 16));
    Chain_InitElem(&m_DrawElem2, M_Draw2, &m_AsciiText);
    return Chain_AddDraw(&m_DrawElem2, 11);
}

void Ascii_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}
