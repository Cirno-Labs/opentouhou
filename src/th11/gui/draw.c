#include "th11/gui/draw.h"

#include "th11/ascii.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/session.h"

#include "core/base/color.h"

#include <stdio.h>
#include <string.h>

static ANM_VM *M_Find(ANM_ID *const id)
{
    ANM_VM *const vm = Anm_Find(*id);
    if (vm == nullptr) {
        *id = 0;
    }
    return vm;
}

static void M_SetTextAlpha(const uint32_t color)
{
    Ascii_SetColor((g_AsciiText->color & 0xffffffu) | (color & 0xff000000u));
}

static void M_ResetText(void)
{
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetScale(1, 1);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetShadow(false);
}

static void M_DrawClearBonus(GUI *const gui)
{
    ANM_VM *const vm = M_Find(&gui->clear_caption);
    if (vm == nullptr) {
        return;
    }
    char text[16];
    snprintf(text, sizeof(text), "%d", gui->clear_bonus);
    const float length = (float)strlen(text);
    const VEC3 pos = { (float)(224.0 - length * 0.5 * 12.0), 200, 0 };
    M_SetTextAlpha(vm->color);
    Ascii_SetShadow(true);
    Ascii_SetFont(ASCII_FONT_RATE);
    Ascii_AddString(pos, text);
    M_SetTextAlpha(0xff000000);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetShadow(false);
}

static void M_DecodeBestTime(
    const int32_t encoded, int32_t *const seconds, int32_t *const hundredths)
{
    const int32_t second = ((encoded / 100) % 100 + 34) % 100;
    const int32_t fraction = (encoded % 100 + 67) % 100;
    if (encoded / 100000 - 22 != second + fraction) {
        *seconds = 999;
        *hundredths = 99;
    } else {
        *seconds = second;
        *hundredths = fraction;
    }
}

static void M_DrawSpellTime(GUI *const gui)
{
    if (!gui->spell_time_shown) {
        return;
    }
    ANM_VM *const vm = M_Find(&gui->spell_time_caption);
    if (!gui->spell.present) {
        gui->spell_time_shown = false;
        Anm_Remove(&gui->spell_time_caption);
    } else if (vm == nullptr) {
        gui->spell_time_shown = false;
    } else {
        M_SetTextAlpha(vm->color);
        Ascii_SetShadow(true);
        Ascii_SetFont(ASCII_FONT_RATE);
        const int32_t seconds = gui->spell.frames / 60;
        Ascii_AddFormat(
            (VEC3) { 222, 192, 0 }, "%3d.", seconds < 1000 ? seconds : 999);
        Ascii_SetScale(0.6f, 0.6f);
        Ascii_AddFormat(
            (VEC3) { 266, 198, 0 }, "%.2ds", gui->spell.frames % 60 * 100 / 60);
        Ascii_SetColor((vm->color & 0xff000000u) | 0x808080u);
        Ascii_SetScale(1, 1);
        int32_t best_seconds;
        int32_t best_hundredths;
        M_DecodeBestTime(
            gui->spell.encoded_best, &best_seconds, &best_hundredths);
        Ascii_AddFormat((VEC3) { 222, 208, 0 }, "%3d.", best_seconds);
        Ascii_SetScale(0.6f, 0.6f);
        Ascii_AddFormat((VEC3) { 266, 214, 0 }, "%.2ds", best_hundredths);
        M_ResetText();
    }
}

static void M_DrawBossGauge(const GUI *const gui)
{
    if (gui->boss.gauge <= 0.0f) {
        return;
    }
    const ANM_DRAW *const draw = Render_GetDraw();
    Anm_DrawSolidBox(
        (VEC2) { 41, 23 },
        (VEC2) { (float)(gui->boss.gauge * 330.0 + 41.0), 25 }, 0xff000000,
        draw);
    Anm_DrawSolidBox(
        (VEC2) { 40, 22 },
        (VEC2) { (float)((float)(gui->boss.gauge * 330.0 + 41.0) - 1.0), 24 },
        0xffffffff, draw);
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        const GUI_BOSS_SECTION *const section = &gui->boss.sections[i];
        if (section->ratio != 0.0f) {
            const float ratio = section->ratio < gui->boss.gauge
                ? section->ratio
                : gui->boss.gauge;
            Anm_DrawSolidBox(
                (VEC2) { 40, 22 }, (VEC2) { (float)(ratio * 330.0 + 40.0), 24 },
                (uint32_t)section->color, draw);
        }
    }
}

static void M_DrawScore(
    const VEC3 pos, const int32_t score, const int32_t last_digit)
{
    if (score >= 100000000) {
        Ascii_AddFormat(pos, "%.9d%d", score, last_digit);
    } else {
        Ascii_AddFormat(pos, " %.8d%d", score, last_digit);
    }
}

static int32_t M_Multiply(const int32_t value, const int32_t factor)
{
    return (int32_t)((uint32_t)value * (uint32_t)factor);
}

static void M_DrawValues(const GUI *const gui)
{
    Ascii_SetFont(ASCII_FONT_RATE);
    M_SetTextAlpha(gui->lives[0].color);
    int32_t high = g_Session->score.high;
    int32_t digit = g_Session->score.high_continues;
    if (g_Session->run.practice) {
        const SCORE_RECORD *const record = Progress_GetRecord(
            g_Session->run.character, g_Session->run.partner);
        const int32_t difficulty = g_Session->run.difficulty;
        const int32_t stage = g_Session->run.stage;
        high = gui->displayed_score;
        if (record != nullptr && difficulty >= 0
            && difficulty < DIFFICULTY_EXTRA && stage >= STAGE_1
            && stage <= STAGE_6
            && record->practice[difficulty][stage - 1].score > high) {
            high = record->practice[difficulty][stage - 1].score;
        }
        digit = 0;
    }
    M_DrawScore((VEC3) { 508, 48, 0 }, high, digit);
    M_DrawScore(
        (VEC3) { 508, 72, 0 }, gui->displayed_score,
        g_Session->player.continues);
    const int32_t power = g_Session->player.power;
    const int32_t unit = g_Session->player.power_unit;
    Ascii_AddFormat((VEC3) { 520, 128, 0 }, "%d.", power / unit);
    Ascii_SetScale(0.6f, 0.6f);
    Ascii_AddFormat(
        (VEC3) { 540, 135, 0 }, "%.2d", M_Multiply(power % unit, 100) / unit);
    Ascii_SetScale(1, 1);
    Ascii_AddFormat(
        (VEC3) { 554, 128, 0 }, "/%d.", g_Session->player.power_max / unit);
    Ascii_SetScale(0.6f, 0.6f);
    Ascii_AddString((VEC3) { 586, 135, 0 }, "00");
    Ascii_SetScale(1, 1);
    Ascii_AddFormat((VEC3) { 520, 152, 0 }, "%d", g_Session->graze);
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetFont(ASCII_FONT_NUMBER);
    Ascii_SetShadow(true);
    M_SetTextAlpha(gui->gauges[0].color);
    const int32_t percent = g_Session->gauge.value >= 10000
        ? 100
        : M_Multiply(g_Session->gauge.value, 100) / 10000;
    int32_t bonus = g_Session->graze / 100;
    if (bonus > 899) {
        bonus = 899;
    }
    bonus = (int32_t)((uint32_t)bonus + (uint32_t)percent);
    const int32_t points = g_Session->point.value / 100;
    Ascii_AddFormat(
        (VEC3) { 48, 455, 0 }, "%.6d*%1.2f", points - points % 10,
        bonus / 100.0);
    M_ResetText();
}

void Gui_Draw(GUI *const gui)
{
    M_DrawClearBonus(gui);
    M_DrawSpellTime(gui);
    M_DrawBossGauge(gui);
    for (int32_t i = 0; i < 4; i++) {
        Anm_DrawSprite(&gui->gauges[i], Render_GetDraw());
    }
    M_DrawValues(gui);
    if (gui->boss.present && !gui->boss.blocked && gui->boss.seconds >= 0
        && gui->msg.script == nullptr) {
        for (int32_t i = 0; i < 2; i++) {
            Anm_DrawSprite(&gui->timer_digits[i], Render_GetDraw());
        }
        Ascii_SetColor(gui->timer_digits[0].color);
        Ascii_SetFont(ASCII_FONT_RATE);
        Ascii_SetShadow(true);
        Ascii_AddString((VEC3) { 394, 16, 0 }, ".");
        Ascii_SetScale(0.6f, 0.6f);
        Ascii_AddFormat((VEC3) { 402, 22, 0 }, "%.2d", gui->boss.hundredths);
        M_ResetText();
    }
}

void Gui_DrawFront(GUI *const gui)
{
    for (int32_t i = 0; i < GUI_LIVES_MAX; i++) {
        Anm_DrawSprite(&gui->lives[i], Render_GetDraw());
    }
    if (gui->boss.present && gui->boss.marker.shown) {
        Anm_DrawSprite(&gui->marker, Render_GetDraw());
    }
}
