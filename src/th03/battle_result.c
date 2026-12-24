#include "th03/battle_result.h"

#include "th03/display/draw.h"
#include "th03/display/text.h"
#include "th03/gauge.h"
#include "th03/score.h"

#include <string.h>

typedef struct {
    uint8_t counts[5];
    uint8_t lives;
    uint16_t step;
    uint16_t low;
    uint16_t high;
    int32_t remaining;
} BATTLE_RESULT;

static const uint16_t m_Weights[5] = { 1000, 10000, 15000, 20000, 30000 };
static BATTLE_RESULT m_Result;

static void M_Label(
    const FONTS_TEXT labels[9], const uint8_t x, const uint8_t y,
    const uint8_t label)
{
    const FONTS_TEXT *const text = &labels[label];
    uint16_t column = x;
    for (int32_t i = 0; i < text->count; i++) {
        const TEXT_GLYPH *const glyph = &text->glyphs[i];
        const uint16_t cells = glyph->advance / 8;
        if (column + cells > TEXT_COLUMNS) {
            break;
        }
        Text_PutGlyph(column, y, glyph, TEXT_WHITE);
        column += cells;
    }
}

static void M_Number(
    const TEXT_GLYPH gaiji[256], const uint8_t x, const uint8_t y,
    const uint8_t value)
{
    if (value >= 100) {
        Text_PutGlyph(x + 18, y, &gaiji[160 + value / 100], TEXT_WHITE);
    }
    if (value >= 10) {
        Text_PutGlyph(x + 20, y, &gaiji[160 + value % 100 / 10], TEXT_WHITE);
    }
    Text_PutGlyph(x + 22, y, &gaiji[160 + value % 10], TEXT_WHITE);
}

void BattleResult_Init(void)
{
    memset(&m_Result, 0, sizeof(m_Result));
}

void BattleResult_Draw(
    const FONTS_TEXT labels[9], const TEXT_GLYPH gaiji[256],
    const SESSION *const session, const uint8_t winner,
    const uint16_t result_frame)
{
    const uint8_t x = 4 + winner * 40;
    if (result_frame % 8 == 1) {
        for (uint8_t i = 0; i < 5; i++) {
            M_Label(labels, x, 8 + i * 2, i);
        }
        M_Label(labels, x, 20, 5);
        M_Label(labels, x, 6, session->stage >= STAGE_9 ? 7 : 6);
        if (session->stage >= STAGE_9) {
            M_Label(labels, x, 18, 8);
        }
        if (result_frame == 1) {
            const GAUGE_PLAYER *const attacks = &g_Gauges->players[winner];
            m_Result.counts[0] = Score_GetComboRecord(winner);
            m_Result.counts[1] = attacks->gauge_attacks;
            m_Result.counts[2] = attacks->boss_attacks;
            m_Result.counts[3] = attacks->boss_reversals;
            m_Result.counts[4] = attacks->boss_panics;
            m_Result.remaining = 0;
            for (uint8_t i = 0; i < 5; i++) {
                m_Result.remaining +=
                    (int32_t)m_Result.counts[i] * m_Weights[i];
            }
            if (session->stage == STAGE_9) {
                m_Result.lives = session->lives;
                m_Result.remaining += (int32_t)m_Result.lives * 100000;
                Score_DisableExtends();
            }
            const uint32_t step = (uint32_t)m_Result.remaining / 192;
            m_Result.step = step > 65535 ? 65535 : (uint16_t)step;
            m_Result.low = m_Result.remaining % 10000;
            m_Result.high = m_Result.remaining / 10000;
        }
        for (uint8_t i = 0; i < 5; i++) {
            M_Number(gaiji, x, 8 + i * 2, m_Result.counts[i]);
        }
        if (session->stage == STAGE_9) {
            M_Number(gaiji, x, 18, m_Result.lives);
        }
    }
    const int16_t left = x * 8;
    for (uint8_t i = 0; i < 5; i++) {
        Draw_Number(left + 216, 64 + i * 16, m_Weights[i], 15, true);
    }
    if (session->stage == STAGE_9) {
        Draw_Number(left + 208, 144, 10000, 15, true);
        Draw_Number(left + 216, 144, 0, 15, true);
    }
    Draw_Number(left + 216, 160, m_Result.low, 12, true);
    if (m_Result.low == 0) {
        Draw_Number(left + 200, 160, 0, 12, true);
        Draw_Number(left + 192, 160, 0, 12, true);
    }
    Draw_Number(left + 184, 160, m_Result.high, 12, false);
    if (m_Result.remaining > m_Result.step) {
        Score_Add(winner, m_Result.step);
        m_Result.remaining -= m_Result.step;
    } else if (m_Result.remaining > 0) {
        Score_Add(winner, (uint16_t)m_Result.remaining);
        m_Result.remaining = 0;
    }
}
