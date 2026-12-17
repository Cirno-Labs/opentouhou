#include "th08/ascii.h"

#include "th08/anm.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/replay.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/settings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_ASCII_SLOT 1
#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 20
#define M_DRAW2_PRIORITY 14
// The original's DrawFps (0x00446f53) measures again once half a second
// passed since its last measurement.
#define M_MEASURE_MS 500

#define M_NUMBER_SPRITE 0x88
#define M_BOSS_MARKER_SPRITE 0x9d
#define M_BOSS_MARKER_FLASH_SPRITE 0x9e
#define M_DEMO_ICON_SCRIPT 11

static ASCII_TEXT m_AsciiText;
const ASCII_TEXT *const g_AsciiText = &m_AsciiText;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_DrawElem2;

// DrawFps's timer: the time of its last measurement, in milliseconds,
// and whether a calc dropped in slow mode skips it.
static struct {
    bool started;
    bool skip;
    uint64_t last;
} m_Measure;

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
    popup->pos.x += g_Playfield->area.x;
    popup->pos.y += g_Playfield->area.y;
}

// Starts a number popup; a brief one ends after 3 frames and sits right of
// pos by 3.5 pixels a glyph.
static void M_AddNumberPopup(
    const VEC3 pos, int32_t count, int32_t value, const uint32_t color,
    const bool brief)
{
    if (m_AsciiText.next_number_popup >= ASCII_NUMBER_POPUP_COUNT) {
        m_AsciiText.next_number_popup = 0;
    }
    ASCII_POPUP *const popup =
        &m_AsciiText.number_popups[m_AsciiText.next_number_popup++];
    popup->active = true;
    Anm_RenewPresentation(&m_AsciiText.number_digit);
    popup->presentation_generation =
        m_AsciiText.number_digit.presentation_generation;
    uint8_t n = 0;
    if (value > 0) {
        popup->digits[n++] = 0xf;
        while (value != 0) {
            popup->digits[n++] = (uint8_t)(value % 10);
            value /= 10;
        }
        popup->digits[n++] = 0xe;
    }
    if (count > 0) {
        while (count != 0) {
            popup->digits[n++] = (uint8_t)(count % 10);
            count /= 10;
        }
    } else {
        popup->digits[n++] = 0;
    }
    popup->digits[n++] = 0xd;
    popup->digit_count = n;
    popup->color = color;
    Timer_Set(&popup->timer, brief ? 0x58 : 0);
    popup->pos = pos;
    if (brief) {
        popup->pos.x += (float)n * 3.5f + g_Playfield->area.x;
    } else {
        popup->pos.x += g_Playfield->area.x;
    }
    popup->pos.y += g_Playfield->area.y;
    popup->scale_x = m_AsciiText.scale_x;
    popup->scale_y = m_AsciiText.scale_y;
}

static ANM_DRAW M_ScreenDraw(const ANM_VIEW view)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(g_Playfield->viewport, view);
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
    Anm_Step(&text->summary_min);
    Anm_Step(&text->summary_max);
    Anm_Step(&text->summary_needle);
    Anm_Step(&text->summary_digit);
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        Anm_Step(&text->boss_markers[i]);
    }
    Anm_Step(&text->summary_bomb_icon);
}

void Ascii_StartScripts(void)
{
    ASCII_TEXT *const text = &m_AsciiText;
    Anm_StartScript(&text->summary, 5);
    Anm_StartScript(&text->summary_max, 7);
    Anm_StartScript(&text->summary_min, 6);
    Anm_StartScript(&text->summary_needle, 8);
    Anm_StartScript(&text->summary_digit, 4);
    Anm_StartScript(&text->summary_bomb_icon, 9);
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        Anm_StartScript(&text->boss_markers[i], 10);
    }
    text->summary_min.pos.x -= (float)g_Session->gauge.min * 56.0f / -10000.0f;
    text->summary_max.pos.x += (float)g_Session->gauge.max * 56.0f / 10000.0f;
    Ascii_SetSummaryInterrupt(text->summary_interrupt);
}

static void M_TickPopups(
    ASCII_POPUP *const popups, const int32_t count, const float rise,
    const int32_t frames)
{
    for (int32_t i = 0; i < count; i++) {
        ASCII_POPUP *const popup = &popups[i];
        if (!popup->active) {
            continue;
        }
        popup->pos.y -= rise * GameTime_GetSpeed();
        Timer_TickAt(&popup->timer, GameTime_GetSpeed());
        if (popup->timer.current > frames) {
            popup->active = false;
        }
    }
}

// Starts the demo icon's script in a demo and steps it, else stops it.
static void M_StepDemoIcon(ASCII_TEXT *const text)
{
    if (g_Session->run.in_demo) {
        if (text->demo_icon.script_index == 0) {
            Anm_StartScript(&text->demo_icon, M_DEMO_ICON_SCRIPT);
        }
        Anm_Step(&text->demo_icon);
    } else {
        text->demo_icon.script_index = 0;
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    ASCII_TEXT *const text = arg;
    if (!Scene_IsOpen(SCENE_PAUSE) && !g_Session->run.out_of_lives
        && !g_Session->fight.deathbomb_freeze) {
        M_TickPopups(text->popups, ASCII_POPUP_COUNT, 0.5f, 60);
        M_TickPopups(text->number_popups, ASCII_NUMBER_POPUP_COUNT, 0.0f, 90);
    }
    M_RunScripts(text);
    M_StepDemoIcon(text);
    text->frame_counter++;
    return CHAIN_CONTINUE;
}

void Ascii_RunLoadCalcs(const int32_t calcs)
{
    ASCII_TEXT *const text = &m_AsciiText;
    for (int32_t calc = 0; calc < calcs; calc++) {
        M_StepDemoIcon(text);
        text->frame_counter++;
    }
}

static bool M_IsBossMarkerFlashing(
    const ASCII_TEXT *const text, const ASCII_BOSS_MARKER_STATE state)
{
    switch (state) {
    case ASCII_BOSS_MARKER_FLASH_SLOW:
        return text->frame_counter % 8 == 0;
    case ASCII_BOSS_MARKER_FLASH:
        return text->frame_counter % 4 == 0;
    case ASCII_BOSS_MARKER_FLASH_FAST:
        return text->frame_counter % 2 == 0;
    default:
        return false;
    }
}

static void M_DrawBossMarkers(ASCII_TEXT *const text, const ANM_DRAW *draw)
{
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        ANM_VM *const marker = &text->boss_markers[i];
        if (marker->pos.x < 56.0f || marker->pos.x > 392.0f) {
            continue;
        }
        const ASCII_BOSS_MARKER_STATE state = text->boss_marker_states[i];
        Anm_SetSprite(marker, M_BOSS_MARKER_SPRITE);
        if (state == ASCII_BOSS_MARKER_DIMMED) {
            Anm_SetAlpha(marker, 0x80);
            M_SetRgb(marker, 0xff, 0x40, 0x40);
        } else if (M_IsBossMarkerFlashing(text, state)) {
            Anm_SetSprite(marker, M_BOSS_MARKER_FLASH_SPRITE);
            Anm_SetAlpha(marker, 0xff);
            M_SetRgb(marker, 0xff, 0xff, 0xff);
        } else {
            // Fades towards 0x60 as the player comes within 64 pixels.
            const float distance =
                fabsf(marker->pos.x - 32.0f - g_Player->pos.x);
            M_SetRgb(marker, 0xff, 0xff, 0xff);
            Anm_SetAlpha(
                marker, distance < 64.0f ? (uint8_t)(distance + 96.0f) : 0xa0);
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
        text->glyph.scale_x = string->scale_x;
        text->glyph.scale_y = string->scale_y;
        const float advance = (float)text->glyph_width * string->scale_x;
        if (clipped != string->in_arena) {
            clipped = string->in_arena;
            Playfield_SetViewport(!clipped);
        }
        const ANM_DRAW draw =
            M_ScreenDraw(clipped ? ANM_VIEW_PLAY_AREA : ANM_VIEW_HUD);
        for (const uint8_t *c = (const uint8_t *)string->text; *c != 0; c++) {
            if (*c == '\n') {
                text->glyph.pos.y += 16.0f * string->scale_y;
                text->glyph.pos.x = string->pos.x;
            } else if (*c == ' ') {
                text->glyph.pos.x += advance;
            } else {
                if (!string->highlight) {
                    Anm_SetSprite(&text->glyph, *c - 1);
                    text->glyph.color = string->color;
                } else {
                    Anm_SetSprite(&text->glyph, *c + 0x8a);
                    text->glyph.color = COLOR_WHITE;
                }
                Anm_DrawUnrotated(&text->glyph, &draw);
                text->glyph.pos.x += advance;
            }
        }
    }
    if (clipped) {
        Playfield_SetViewport(true);
    }
    const ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
    M_DrawBossMarkers(text, &draw);
}

static void M_ClearStrings(ASCII_TEXT *const text)
{
    for (int32_t i = 0; i < text->string_count; i++) {
        Mem_Free(text->strings[i].text);
        text->strings[i].text = nullptr;
    }
    text->string_count = 0;
}

// Tells whether DrawFps measures now, half a second after its last
// measurement, and moves its timer on when it does. A clock that went
// back starts the timer again.
static bool M_Measures(void)
{
    if (m_Measure.skip) {
        return false;
    }
    const uint64_t now = Host_GetWallClock();
    if (!m_Measure.started || now < m_Measure.last) {
        m_Measure.started = true;
        m_Measure.last = now;
    }
    if (now - m_Measure.last < M_MEASURE_MS) {
        return false;
    }
    m_Measure.last = now;
    return true;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    ASCII_TEXT *const text = arg;
    // A measurement in a frame that draws shows the replay's recorded rate.
    if (M_Measures() && g_Session->run.in_replay && g_Session->run.playing) {
        snprintf(
            text->replay_rate, sizeof(text->replay_rate), "%2d",
            g_ReplayPlayback->fps);
    }
    if (g_Settings->show_fps && !text->hide_frame_rate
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
        if (g_Session->run.in_replay && g_Session->run.playing) {
            text->color = g_ReplayPlayback->fps_warning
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
    M_ClearStrings(text);
    if (text->demo_icon.script_index != 0) {
        ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
        draw.interpolate = true;
        Anm_DrawUnrotated(&text->demo_icon, &draw);
    }
    return CHAIN_CONTINUE;
}

// Fades a popup from 0xd0 to 0x50 as the player comes within 64 pixels of
// it, through 32 pixels.
static uint8_t M_GetPopupAlpha(const ASCII_POPUP *const popup)
{
    const float dx = g_Player->pos.x - popup->pos.x;
    const float dy = g_Player->pos.y - popup->pos.y;
    const int32_t distance_sq = X87_Ftol(dx * dx + dy * dy);
    if (distance_sq > 0x1000) {
        return 0xd0;
    }
    if (distance_sq > 0x400) {
        return (uint8_t)((distance_sq - 0x400) * 0x80 / 0xc00 + 0x50);
    }
    return 0x50;
}

static void M_DrawPopup(
    ASCII_TEXT *const text, const ASCII_POPUP *const popup, ANM_DRAW *draw)
{
    text->digit.pos.x = popup->pos.x - (float)(popup->digit_count << 2);
    text->digit.pos.y = popup->pos.y;
    text->digit.color = popup->color;
    const uint8_t alpha = M_GetPopupAlpha(popup);
    text->digit.scale_x = text->scale_x;
    text->digit.scale_y = text->scale_y;
    for (int32_t i = popup->digit_count - 1; i >= 0; i--) {
        const uint8_t digit = popup->digits[i];
        if (popup->timer.current < 52) {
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

static void M_DrawNumberPopup(
    ASCII_TEXT *const text, const ASCII_POPUP *const popup, ANM_DRAW *draw)
{
    ANM_VM *const digit = &text->number_digit;
    digit->pos.x = popup->pos.x - (float)popup->digit_count * 3.5f;
    digit->pos.y = popup->pos.y;
    digit->color = popup->color;
    const uint8_t alpha = M_GetPopupAlpha(popup);
    digit->scale_x = popup->scale_x;
    digit->scale_y = popup->scale_y;
    for (int32_t i = popup->digit_count - 1; i >= 0; i--) {
        Anm_SetSprite(digit, popup->digits[i] + M_NUMBER_SPRITE);
        Anm_SetAlpha(digit, alpha);
        ANM_VM vm = *digit;
        vm.presentation_generation = popup->presentation_generation;
        draw->part = (uint32_t)i;
        Anm_DrawUnrotated(&vm, draw);
        digit->pos.x += 7.0f * popup->scale_x;
    }
}

static void M_DrawPercentDigit(
    ASCII_TEXT *const text, const int32_t sprite, const float advance,
    ANM_DRAW *const draw)
{
    Anm_SetSprite(&text->summary_digit, sprite);
    Anm_DrawUnrotated(&text->summary_digit, draw);
    draw->part++;
    text->summary_digit.pos.x += advance;
}

// Draws value in hundredths at pos: a minus, the whole part, a point, two
// smaller decimals, then a percent sign. Shows 100.00 for 10000 and more.
static void M_DrawPercent(
    ASCII_TEXT *const text, const VEC3 pos, const int32_t value,
    const uint32_t color, ANM_DRAW *const draw)
{
    ANM_VM *const digit = &text->summary_digit;
    const int32_t magnitude = abs(value);
    int32_t length = value < 0 ? 5 : 4;
    if (magnitude >= 10000) {
        length += 3;
    } else if (magnitude >= 1000) {
        length += 2;
    } else {
        length += 1;
    }
    digit->pos = pos;
    digit->pos.x -= (float)length * 3.5f - 3.5f - 4.0f;
    digit->color = color;
    if (value < 0) {
        M_DrawPercentDigit(text, 0x94, 7.0f, draw);
    }
    int32_t whole[3] = { 1, 0, 0 };
    int32_t whole_count = 3;
    int32_t hundredths = 0;
    if (magnitude < 1000) {
        whole[0] = magnitude / 100;
        whole_count = 1;
        hundredths = magnitude % 100;
    } else if (magnitude < 10000) {
        whole[0] = magnitude / 1000;
        whole[1] = magnitude / 100 % 10;
        whole_count = 2;
        hundredths = magnitude % 100;
    }
    for (int32_t i = 0; i < whole_count; i++) {
        M_DrawPercentDigit(text, whole[i] + M_NUMBER_SPRITE, 7.0f, draw);
    }
    M_DrawPercentDigit(text, 0x93, 5.0f, draw);
    digit->scale_x = 0.8f;
    digit->scale_y = 0.8f;
    digit->pos.y += 2.0f;
    M_DrawPercentDigit(text, hundredths / 10 + M_NUMBER_SPRITE, 5.0f, draw);
    M_DrawPercentDigit(text, hundredths % 10 + M_NUMBER_SPRITE, 7.0f, draw);
    digit->scale_x = 1.0f;
    digit->scale_y = 1.0f;
    digit->pos.y -= 2.0f;
    M_DrawPercentDigit(text, 0x92, 0.0f, draw);
}

static void M_ColorGaugeDigit(ANM_VM *const digit)
{
    if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)) {
        M_SetRgb(digit, 0x70, 0x70, 0xff);
    } else if (Session_IsGaugeAt(SESSION_GAUGE_LOW2)) {
        M_SetRgb(digit, 0xb0, 0xb0, 0xff);
    } else if (Session_IsGaugeAt(SESSION_GAUGE_HIGH1)) {
        M_SetRgb(digit, 0xff, 0x70, 0x70);
    } else if (Session_IsGaugeAt(SESSION_GAUGE_HIGH2)) {
        M_SetRgb(digit, 0xff, 0xb0, 0xb0);
    } else {
        M_SetRgb(digit, 0xff, 0xff, 0xff);
    }
}

static void M_DrawSummary(ASCII_TEXT *const text, ANM_DRAW *const draw)
{
    ANM_VM *const digit = &text->summary_digit;
    const float gauge = (float)g_Session->gauge.value;
    draw->part = 0;
    text->summary_needle.pos.x =
        gauge * 112.0f / 2.0f / 10000.0f + text->summary.pos.x + 64.0f;
    Anm_DrawRotatedNoRound(&text->summary_needle, draw);
    draw->part++;
    digit->pos.x =
        gauge * 80.0f / 2.0f / 10000.0f + text->summary.pos.x + 64.0f;
    digit->pos.y = text->summary_needle.pos.y - 7.0f;
    digit->pos.z = text->summary_needle.pos.z;
    Anm_SetAlpha(digit, (uint8_t)(text->summary.color >> 24));
    M_ColorGaugeDigit(digit);
    text->summary.color = digit->color;
    Anm_DrawUnrotated(&text->summary, draw);
    draw->part++;
    Anm_DrawUnrotated(&text->summary_min, draw);
    draw->part++;
    Anm_DrawUnrotated(&text->summary_max, draw);
    draw->part++;
    M_DrawPercent(text, digit->pos, g_Session->gauge.value, digit->color, draw);

    int32_t value = g_Session->player.max_point_value;
    int32_t div = 10000000;
    bool shown = false;
    digit->pos.x = text->summary.pos.x + 62.0f - 14.0f;
    digit->pos.y = text->summary.pos.y + 3.0f + 8.0f;
    for (int32_t i = 0; i < 8; i++, div /= 10) {
        if (value / div != 0) {
            shown = true;
        }
        if (shown) {
            Anm_SetSprite(digit, value / div + M_NUMBER_SPRITE);
            Anm_DrawUnrotated(digit, draw);
            draw->part++;
            digit->pos.x += 7.0f;
        }
        value %= div;
    }
}

// Darkens the play area outside a square of ring_radius around the player,
// from the top and bottom strips' full width and the sides' between them,
// and draws the ring on its edge.
static void M_DrawRing(ASCII_TEXT *const text, ANM_DRAW *draw)
{
    const PLAY_RECT *const area = &g_Playfield->area;
    const float left = area->x;
    const float top = area->y;
    const float right = left + area->width;
    const float bottom = top + area->height;
    const VEC2 shake = Anm_GetShake();
    const float x = g_Player->pos.x + left + shake.x;
    const float y = g_Player->pos.y + top + shake.y;
    const float radius = text->ring_radius;
    const uint32_t tint = (uint32_t)text->ring_alpha << 24;
    if (x - radius > left) {
        Anm_DrawBox((VEC2) { left, top }, (VEC2) { x - radius, bottom }, tint);
    }
    if (right > x + radius) {
        Anm_DrawBox((VEC2) { x + radius, top }, (VEC2) { right, bottom }, tint);
    }
    const float from = fmaxf(x - radius, left);
    const float to = fminf(x + radius, right);
    if (y - radius > top) {
        Anm_DrawBox((VEC2) { from, top }, (VEC2) { to, y - radius }, tint);
    }
    if (bottom > y + radius) {
        Anm_DrawBox((VEC2) { from, y + radius }, (VEC2) { to, bottom }, tint);
    }
    ANM_VM *const ring = &text->ring;
    Anm_StartScript(ring, EFFECT_FIRST_SCRIPT + 0x69);
    ring->scale_x = radius / 63.0f;
    ring->scale_y = ring->scale_x;
    ring->pos = g_Player->pos;
    ring->pos.x += left;
    ring->pos.y += top;
    Anm_SetAlpha(ring, (uint8_t)text->ring_alpha);
    ANM_DRAW ring_draw = *draw;
    ring_draw.interpolate = false; // stays on the strips' edges
    Anm_DrawUnrotated(ring, &ring_draw);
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
    if (text->ring_alpha > 0) {
        M_DrawRing(text, &draw);
    }
    for (int32_t i = 0; i < ASCII_NUMBER_POPUP_COUNT; i++) {
        const ASCII_POPUP *const popup = &text->number_popups[i];
        if (popup->active) {
            M_DrawNumberPopup(text, popup, &draw);
        }
    }
    Anm_SetShake(0.0f, 0.0f);
    if (text->summary.shown) {
        M_DrawSummary(text, &draw);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    const bool capture_background = m_AsciiText.capture_background;
    memset(&m_AsciiText, 0, sizeof(m_AsciiText));
    memset(&m_Measure, 0, sizeof(m_Measure));
    m_AsciiText.capture_background = capture_background;
    MUST(Anm_Load(M_ASCII_SLOT, "ascii.anm", 0));
    MUST(Anm_Load(ASCII_CAPTURE_SLOT, "capture.anm", ASCII_CAPTURE_SPRITE));
    Ascii_Reset();
    Ascii_StartScripts();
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
    for (int32_t i = 0; i < text->string_count; i++) {
        Mem_Free(text->strings[i].text);
    }
    memset(&text->digit, 0, sizeof(text->digit));
    memset(&text->number_digit, 0, sizeof(text->number_digit));
    memset(&text->glyph, 0, sizeof(text->glyph));
    memset(text->strings, 0, sizeof(text->strings));
    memset(text->popups, 0, sizeof(text->popups));
    memset(text->number_popups, 0, sizeof(text->number_popups));
    text->string_count = 0;
    text->in_arena = false;
    text->highlight = false;
    text->next_popup = 0;
    text->next_popup2 = 0;
    text->color = COLOR_WHITE;
    text->scale_x = 1.0f;
    text->scale_y = 1.0f;
    // Retail anchors the digits here, then InitVm clears the anchor again.
    Anm_ResetVm(&text->digit);
    Anm_SetSprite(&text->digit, 0);
    Anm_ResetVm(&text->number_digit);
    Anm_SetSprite(&text->number_digit, M_NUMBER_SPRITE);
    Anm_ResetVm(&text->glyph);
    Anm_SetSprite(&text->glyph, 0x20);
    text->digit.pos.z = 0.1f;
    text->glyph_width = 13;
}

void Ascii_SetFrameRate(const float rate)
{
    snprintf(
        m_AsciiText.frame_rate, sizeof(m_AsciiText.frame_rate), "%.02ffps",
        (double)rate);
}

void Ascii_MeasureLoad(void)
{
    M_Measures();
}

void Ascii_SkipMeasure(const bool skip)
{
    m_Measure.skip = skip;
}

void Ascii_SetColor(const uint32_t color)
{
    m_AsciiText.color = color;
}

void Ascii_SetAlpha(const uint8_t alpha)
{
    m_AsciiText.color = (m_AsciiText.color & 0xffffffu) | (uint32_t)alpha << 24;
}

void Ascii_SetHighlight(const bool highlight)
{
    m_AsciiText.highlight = highlight;
}

void Ascii_SetSummaryInterrupt(const int16_t interrupt)
{
    m_AsciiText.summary.pending_interrupt = interrupt;
    m_AsciiText.summary_min.pending_interrupt = interrupt;
    m_AsciiText.summary_max.pending_interrupt = interrupt;
    m_AsciiText.summary_needle.pending_interrupt = interrupt;
    m_AsciiText.summary_interrupt = interrupt;
}

void Ascii_DrawPercent(
    const VEC3 pos, const int32_t value, const uint32_t color)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    M_DrawPercent(&m_AsciiText, pos, value, color, &draw);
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

void Ascii_EnableBackgroundCapture(const bool enabled)
{
    m_AsciiText.capture_background = enabled;
}

void Ascii_SetRing(const int32_t alpha, const float radius)
{
    m_AsciiText.ring_alpha = alpha;
    m_AsciiText.ring_radius = radius;
}

void Ascii_MoveBossMarker(const int32_t index, const VEC3 pos)
{
    m_AsciiText.boss_markers[index].pos = pos;
}

void Ascii_SetBossMarkerState(
    const int32_t index, const ASCII_BOSS_MARKER_STATE state)
{
    m_AsciiText.boss_marker_states[index] = state;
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
        // The original keeps the highlight only under color-add emulation
        // or without color blending, and LoadConfig always turns the
        // emulation on.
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

int32_t Ascii_AddFormatLen(const VEC3 pos, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    char *const text = Str_FormatV(format, args);
    va_end(args);
    Ascii_AddString(pos, text);
    const int32_t length = (int32_t)strlen(text);
    Mem_Free(text);
    return length;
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

void Ascii_AddNumberPopup(
    const VEC3 pos, const int32_t count, const int32_t value,
    const uint32_t color)
{
    M_AddNumberPopup(pos, count, value, color, false);
}

void Ascii_AddNumberPopupBrief(
    const VEC3 pos, const int32_t count, const int32_t value,
    const uint32_t color)
{
    M_AddNumberPopup(pos, count, value, color, true);
}

RESULT Ascii_Register(void)
{
    m_AsciiText.hide_frame_rate = false;
    Chain_InitElem(&m_CalcElem, M_Update, &m_AsciiText);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &m_AsciiText);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_DrawElem2, M_Draw2, &m_AsciiText);
    return Chain_AddDraw(&m_DrawElem2, M_DRAW2_PRIORITY);
}
