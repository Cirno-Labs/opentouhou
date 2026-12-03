#include "th03/screens/results.h"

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
} RESULTS;

static const uint16_t m_Weights[5] = { 1000, 10000, 15000, 20000, 30000 };
static RESULTS m_Results;

static void M_Label(
    const FONTS_TEXT labels[9], const uint8_t x, const uint8_t y,
    const uint8_t label)
{
    const FONTS_TEXT *const text = &labels[label];
    uint8_t column = x;
    for (int32_t i = 0; i < text->count; i++) {
        Text_PutGlyph(column, y, &text->glyphs[i], TEXT_WHITE);
        column += text->glyphs[i].advance / 8;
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

void Results_Init(void)
{
    memset(&m_Results, 0, sizeof(m_Results));
}

void Results_Draw(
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
            const GAUGE_RECORD attacks = Gauge_GetRecord(winner);
            m_Results.counts[0] = Score_GetComboRecord(winner);
            m_Results.counts[1] = attacks.gauge;
            m_Results.counts[2] = attacks.boss;
            m_Results.counts[3] = attacks.reversals;
            m_Results.counts[4] = attacks.panics;
            m_Results.remaining = 0;
            for (uint8_t i = 0; i < 5; i++) {
                m_Results.remaining +=
                    (int32_t)m_Results.counts[i] * m_Weights[i];
            }
            if (session->stage == STAGE_9) {
                m_Results.lives = session->lives;
                m_Results.remaining += (int32_t)m_Results.lives * 100000;
                Score_DisableExtends();
            }
            const uint32_t step = (uint32_t)m_Results.remaining / 192;
            m_Results.step = step > 65535 ? 65535 : (uint16_t)step;
            m_Results.low = m_Results.remaining % 10000;
            m_Results.high = m_Results.remaining / 10000;
        }
        for (uint8_t i = 0; i < 5; i++) {
            M_Number(gaiji, x, 8 + i * 2, m_Results.counts[i]);
        }
        if (session->stage == STAGE_9) {
            M_Number(gaiji, x, 18, m_Results.lives);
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
    Draw_Number(left + 216, 160, m_Results.low, 12, true);
    if (m_Results.low == 0) {
        Draw_Number(left + 200, 160, 0, 12, true);
        Draw_Number(left + 192, 160, 0, 12, true);
    }
    Draw_Number(left + 184, 160, m_Results.high, 12, false);
    if (m_Results.remaining > m_Results.step) {
        Score_Add(winner, m_Results.step);
        m_Results.remaining -= m_Results.step;
    } else if (m_Results.remaining > 0) {
        Score_Add(winner, (uint16_t)m_Results.remaining);
        m_Results.remaining = 0;
    }
}
