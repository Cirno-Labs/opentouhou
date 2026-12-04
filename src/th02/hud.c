#include "th02/hud.h"

#include "th02/display/text.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/wait.h"

#include "core/base/assert.h"

#include <string.h>

static const uint8_t m_Levels[] = {
    0, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 8, 9,
};

static const uint8_t m_Colors[] = {
    TRAM_RED,  TRAM_RED,   TRAM_RED,  TRAM_MAGENTA, TRAM_MAGENTA,
    TRAM_BLUE, TRAM_GREEN, TRAM_CYAN, TRAM_YELLOW,
};

static const uint8_t m_Max[] = {
    GAIJI_MAX, GAIJI_MAX + 1, GAIJI_MAX + 2, GAIJI_MAX + 3, GAIJI_MAX + 4, 0,
};

static void M_Tally(const uint16_t y, const int8_t value, const uint8_t glyph)
{
    for (int i = 0; i < value; i++) {
        Text_PutGaiji((uint16_t)(62 + i * 2), y, glyph, TRAM_WHITE);
    }
    for (int i = value; i < 5; i++) {
        Text_PutGaiji((uint16_t)(62 + i * 2), y, GAIJI_BLANK, TRAM_WHITE);
    }
}

void Hud_DrawScore(const uint16_t y, int32_t value)
{
    int32_t divisor = 1000000;
    for (uint16_t x = 56; x < 70; x += 2) {
        const int16_t numeral = (int16_t)(value / divisor);
        value -= numeral * divisor;
        divisor /= 10;
        Text_PutGaiji(x, y, (uint8_t)(GAIJI_DIGIT_0 + numeral), TRAM_WHITE);
    }
}

static void M_Continues(const uint16_t y, const int16_t value)
{
    Text_PutGaiji(
        70, y, (uint8_t)(GAIJI_DIGIT_0 + (value >= 10 ? 9 : value)),
        TRAM_WHITE);
}

void Hud_DrawLives(const int8_t value)
{
    M_Tally(17, value, GAIJI_LIFE);
}

void Hud_DrawBombs(const int8_t value)
{
    M_Tally(15, value, GAIJI_BOMB);
}

uint8_t Hud_DrawPower(const uint8_t power)
{
    ASSERT(power < 84);
    const uint8_t level = m_Levels[power >> 2];
    if (level == 9) {
        Text_PutGaijiString(62, 20, m_Max, TRAM_WHITE);
    } else {
        uint8_t bar[] = {
            GAIJI_BLANK, GAIJI_BLANK, GAIJI_BLANK, GAIJI_BLANK, GAIJI_BLANK, 0,
        };
        int remaining = (int)power - 16;
        int i = 0;
        while (remaining > 0) {
            bar[i++] = GAIJI_POWER_BAR + 15;
            remaining -= 16;
        }
        bar[i] = GAIJI_POWER_BAR + (((int)power - 1) & 15);
        Text_PutGaijiString(62, 20, bar, m_Colors[level]);
    }
    return level;
}

static const char *const m_Ranks[] = {
    "EASY   ", "NORMAL ", "HARD   ", "LUNATIC", "EXTRA  ",
};

static const uint8_t m_Score[] = { GAIJI_SCORE_LABEL, GAIJI_SCORE_LABEL + 1,
                                   GAIJI_SCORE_LABEL + 2, 0 };
static const uint8_t m_Highest[] = { GAIJI_HI_LABEL, GAIJI_SCORE_LABEL,
                                     GAIJI_SCORE_LABEL + 1,
                                     GAIJI_SCORE_LABEL + 2, 0 };
static const uint8_t m_Lives[] = { GAIJI_LIVES_LABEL, GAIJI_LIVES_LABEL + 1,
                                   0 };
static const uint8_t m_Bombs[] = { GAIJI_BOMBS_LABEL, GAIJI_BOMBS_LABEL + 1,
                                   0 };
static const uint8_t m_Power[] = { GAIJI_POWER_LABEL, GAIJI_POWER_LABEL + 1,
                                   0 };

uint8_t Hud_Put(
    const SCORE *const score, const uint16_t continues, const uint8_t rank,
    const uint8_t power)
{
    ASSERT(rank <= SESSION_EXTRA_RANK);
    Text_PutGaijiString(61, 5, m_Score, TRAM_YELLOW);
    Hud_DrawScore(6, score->value);
    M_Continues(6, (int16_t)continues);
    Text_PutGaijiString(60, 3, m_Highest, TRAM_YELLOW);
    Hud_DrawScore(4, score->highest);
    M_Continues(4, score->highest_continues);
    Text_PutGaijiString(57, 17, m_Lives, TRAM_YELLOW);
    Hud_DrawLives(score->lives);
    Text_PutGaijiString(57, 15, m_Bombs, TRAM_YELLOW);
    Hud_DrawBombs(score->bombs);
    Text_PutGaijiString(57, 20, m_Power, TRAM_YELLOW);
    const uint8_t level = Hud_DrawPower(power);
    Text_PutGaijiString(
        57, 22, Text_ToGaiji(m_Ranks[rank]).glyphs,
        rank == DIFFICULTY_EASY //
            ? TRAM_GREEN
            : rank == DIFFICULTY_NORMAL //
                ? TRAM_CYAN
                : rank == DIFFICULTY_HARD //
                    ? TRAM_MAGENTA
                    : TRAM_RED);
    return level;
}

void Hud_WipePlayfield(void)
{
    const TEXT_CHARACTER space = { .code = 0x20 };
    for (uint16_t y = 1; y < 24; y++) {
        for (uint16_t x = 4; x < 52; x++) {
            Text_PutCharacter(x, y, &space, TRAM_WHITE);
        }
    }
}

static void M_Draw(const HUD_WIPE *const wipe)
{
    for (uint16_t x = 0; x < 24; x++) {
        int cel = wipe->frame - (x / 2);
        if (cel < 0) {
            cel = 0;
        } else if (cel > 8) {
            cel = 8;
        }
        for (uint16_t y = 1; y < 24; y++) {
            Text_PutGaiji(4 + x * 2, y, wipe->first + cel, TRAM_BLACK);
        }
    }
}

void Hud_BeginWipe(HUD_WIPE *const wipe, const bool leave)
{
    memset(wipe, 0, sizeof(*wipe));
    wipe->first = leave ? GAIJI_WIPE_CLOSE : GAIJI_WIPE_OPEN;
    M_Draw(wipe);
    Wait_Delay(&wipe->wait, 2);
}

bool Hud_UpdateWipe(HUD_WIPE *const wipe)
{
    if (wipe->complete) {
        return true;
    }
    if (!Wait_Ready(&wipe->wait, nullptr, 0)) {
        return false;
    }
    wipe->frame++;
    if (wipe->frame == 21) {
        wipe->complete = true;
        return true;
    }
    M_Draw(wipe);
    Wait_Delay(&wipe->wait, 2);
    return false;
}
