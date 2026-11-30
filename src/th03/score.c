#include "th03/score.h"

#include "th03/display/draw.h"
#include "th03/display/patterns.h"
#include "th03/display/text.h"
#include "th03/hud.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    uint16_t bonus;
    uint16_t bonus_max;
    uint8_t time;
    uint8_t hits;
    uint8_t hits_max;
} COMBO;

typedef struct {
    uint8_t digits[2][8];
    COMBO combos[2];
    uint8_t extends;
    uint8_t credit_digit;
} SCORE;

static SCORE m_Score;

static void M_Digit(
    const int16_t left, const int16_t top, const uint8_t digit,
    const uint8_t color)
{
    if (digit >= 10) {
        return;
    }
    const uint8_t *const rows = Patterns_Score(digit);
    for (uint8_t y = 1; y < 8; y++) {
        for (uint8_t x = 0; x < 8; x++) {
            if ((rows[y] & (0x80 >> x)) != 0) {
                Draw_Pixel(left + x, top + y, color);
            }
        }
    }
}

static void M_Points(const uint8_t player, uint16_t points, const uint8_t color)
{
    bool leading = true;
    int16_t left = 40 + player * 320;
    for (uint16_t power = 10000; power != 0; power /= 10, left += 8) {
        const uint8_t digit = points / power;
        points %= power;
        if (digit != 0) {
            leading = false;
        }
        if (!leading || power == 1) {
            M_Digit(left, 24, digit, color);
        }
    }
    M_Digit(left, 24, 0, color);
}

static void M_Label(const uint8_t player, const TEXT_GLYPH gaiji[256])
{
    const uint8_t column = 4 + player * 40;
    const uint8_t hits = m_Score.combos[player].hits;
    Text_PutGlyph(column + 4, 2, &gaiji[12], TEXT_WHITE);
    Text_PutGlyph(column + 6, 2, &gaiji[13], TEXT_WHITE);
    const uint8_t box[4] = { 10, 11, 14, 15 };
    for (uint8_t i = 0; i < 4; i++) {
        Text_PutGlyph(column + i * 2, 3, &gaiji[box[i]], TEXT_WHITE);
    }
    Text_PutGlyph(
        column, 2, &gaiji[hits >= 10 ? 0xa0 + hits / 10 : 0xcf], TEXT_WHITE);
    Text_PutGlyph(column + 2, 2, &gaiji[0xa0 + hits % 10], TEXT_WHITE);
}

static void M_ClearLabel(const uint8_t player)
{
    const TEXT_GLYPH space = { .advance = 8 };
    for (uint8_t row = 2; row <= 3; row++) {
        for (uint8_t column = 4 + player * 40; column < 12 + player * 40;
             column++) {
            Text_PutGlyph(
                column, row, &space, g_Text->cells[row][column].attribute);
        }
    }
}

void Score_Begin(const SESSION *const session)
{
    memset(&m_Score, 0, sizeof(m_Score));
    m_Score.extends = 255;
    if (session->mode == SESSION_STORY) {
        memcpy(m_Score.digits[0], session->scores[0], 8);
        const uint8_t million = m_Score.digits[0][6];
        if (million < 2 && m_Score.digits[0][7] == 0) {
            m_Score.extends = million;
        }
        m_Score.credit_digit = (uint8_t)(3 - session->credits);
    }
}

void Score_Commit(SESSION *const session, const uint8_t player)
{
    ASSERT(player < 2);
    memcpy(session->scores[player], m_Score.digits[player], 8);
    memset(session->scores[player ^ 1], 0, 8);
}

void Score_Add(const uint8_t player, uint16_t points)
{
    ASSERT(player < 2);
    uint8_t carry = 0;
    for (uint8_t i = 0; i < 7; i++) {
        const uint8_t sum = m_Score.digits[player][i] + points % 10 + carry;
        m_Score.digits[player][i] = sum % 10;
        carry = sum / 10;
        points /= 10;
    }
    m_Score.digits[player][7] += carry + points;
}

uint16_t Score_AddCombo(
    const uint8_t player, uint8_t hits, const uint16_t bonus)
{
    ASSERT(player < 2);
    COMBO *const combo = &m_Score.combos[player];
    if (hits < 2) {
        return combo->bonus;
    }
    const uint32_t total = combo->bonus + (uint32_t)bonus;
    combo->bonus = total > UINT16_MAX ? UINT16_MAX : (uint16_t)total;
    if (hits > combo->hits_max) {
        combo->hits_max = hits;
    }
    if (combo->bonus > combo->bonus_max) {
        combo->bonus_max = combo->bonus;
    }
    if (hits > 99) {
        hits = 99;
        if (combo->bonus != UINT16_MAX) {
            combo->time = 80;
        }
    }
    if (hits > combo->hits || combo->time < 32) {
        combo->hits = hits;
        if (combo->bonus != UINT16_MAX) {
            combo->time = 80;
        }
    }
    return combo->bonus;
}

bool Score_Draw(SESSION *const session, const TEXT_GLYPH gaiji[256])
{
    for (int16_t player = 1; player >= 0; player--) {
        int16_t left = 224 + player * 320;
        bool leading = true;
        for (int16_t i = 7; i >= 0; i--, left += 8) {
            const uint8_t digit = m_Score.digits[player][i];
            if (digit != 0) {
                leading = false;
            }
            if (!leading) {
                M_Digit(left, 8, digit, 15);
            }
        }
        M_Digit(left, 8, player == 0 ? m_Score.credit_digit : 0, 15);
    }
    if (m_Score.extends >= m_Score.digits[0][6]) {
        return false;
    }
    session->lives++;
    Hud_DrawLives(gaiji, session->lives);
    m_Score.extends++;
    if (m_Score.extends >= 2) {
        m_Score.extends = 255;
    }
    return true;
}

void Score_DrawCombos(const TEXT_GLYPH gaiji[256], const uint16_t result_frame)
{
    for (uint8_t player = 0; player < 2; player++) {
        COMBO *const combo = &m_Score.combos[player];
        if (combo->time == 0) {
            continue;
        }
        if (combo->time == 80) {
            M_Label(player, gaiji);
        }
        combo->time--;
        const uint8_t color =
            combo->time < 32 && (result_frame & 3) < 2 ? 8 : 12;
        M_Points(player, combo->bonus, color);
        if (combo->time == 0) {
            M_ClearLabel(player);
            combo->hits = 0;
            Score_Add(player, combo->bonus);
            combo->bonus = 0;
        }
    }
}
