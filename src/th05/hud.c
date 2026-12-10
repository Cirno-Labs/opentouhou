#include "th05/hud.h"

#include "th05/display/text.h"

#include "core/base/assert.h"

#include <string.h>

static const uint8_t m_HighScore[] = { 0xd6, 0xd7, 0xd8, 0xd9 };
static const uint8_t m_Score[] = { 0xd7, 0xd8, 0xd9 };
static const uint8_t m_Reigeki[] = { 0xda, 0xdb };
static const uint8_t m_Reimu[] = { 0xdc, 0xdd };
static const uint8_t m_Reiryoku[] = { 0xde, 0xdf };
static const uint8_t m_Bomb[] = { 0xe0, 0xe1 };
static const uint8_t m_Player[] = { 0xe2, 0xe3 };
static const uint8_t m_Power[] = { 0xe4, 0xe5 };
static const uint8_t m_Enemy[] = { 0xea, 0xeb, 0xec };
static const uint8_t m_Total[] = { 0xed, 0xee };
static const uint8_t m_Blank[8] = { 2, 2, 2, 2, 2, 2, 2, 2 };
static const uint8_t m_FullBar[8] = {
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
};

static const uint8_t m_HpColors[] = { 0x41, 0x61, 0xa1, 0xc1, 0xe1 };
static const uint8_t m_DreamColors[] = {
    0x41, 0x41, 0x61, 0x61, 0x21, 0x81, 0xa1, 0xc1, 0xe1,
};

static const uint8_t m_PowerColors[] = {
    0x41, 0x41, 0x41, 0x61, 0x61, 0x21, 0x81, 0xa1, 0xc1, 0xe1,
};

static const uint8_t m_Ranks[5][7] = {
    { 0xae, 0xaa, 0xbc, 0xc2, 2, 2, 2 },
    { 0xb7, 0xb8, 0xbb, 0xb6, 0xaa, 0xb5, 2 },
    { 0xb1, 0xaa, 0xbb, 0xad, 2, 2, 2 },
    { 0xb5, 0xbe, 0xb7, 0xaa, 0xbd, 0xb2, 0xac },
    { 0xae, 0xc1, 0xbd, 0xbb, 0xaa, 2, 2 },
};

static struct {
    const HUD_ASSETS *assets;
    int16_t hp;
    uint8_t dream;
    uint8_t score_row[9];
} m_Hud;

static void M_Put(
    const int16_t column, const int16_t row, const uint8_t *const glyphs,
    const size_t limit, const uint16_t attribute)
{
    size_t count = 0;
    while (count < limit && glyphs[count] != 0) {
        count++;
    }
    Text_PutGaijiText(column, row, glyphs, count, attribute);
}

static void M_Count(const int16_t row, uint16_t value, const uint16_t attribute)
{
    uint8_t glyphs[5];
    bool started = false;
    unsigned divisor = 10000;
    for (size_t i = 0; i < 4; i++) {
        const unsigned digit = value / divisor;
        value %= divisor;
        divisor /= 10;
        started = started || digit != 0;
        glyphs[i] = started ? (uint8_t)(0xa0 + digit) : 2;
    }
    glyphs[4] = (uint8_t)(0xa0 + value);
    M_Put(62, row, glyphs, ARRAY_SIZE(glyphs), attribute);
}

static void M_Icons(
    const int16_t row, int8_t value, const uint8_t icon, const bool small)
{
    if (small) {
        int16_t i = 0;
        for (; i < value; i++) {
            Text_PutGaiji(62 + i * 2, row, icon, TEXT_WHITE);
        }
        for (; i < 5; i++) {
            Text_PutGaiji(62 + i * 2, row, 2, TEXT_WHITE);
        }
    } else {
        Text_PutText(62, row, &m_Hud.assets->high_count, TEXT_WHITE);
        if (value >= 10) {
            Text_PutGaiji(68, row, (uint8_t)(0xa0 + value / 10), TEXT_WHITE);
            value %= 10;
        }
        Text_PutGaiji(70, row, (uint8_t)(0xa0 + value), TEXT_WHITE);
    }
}

static void M_Bar(
    const int16_t row, const int16_t value, const uint16_t attribute)
{
    if (value >= 128) {
        M_Put(56, row, m_FullBar, ARRAY_SIZE(m_FullBar), attribute);
        return;
    }
    uint8_t glyphs[8];
    int16_t remaining = value - 16;
    size_t i = 0;
    while (remaining > 0) {
        glyphs[i++] = 0x2f;
        remaining -= 16;
    }
    glyphs[i++] = 0x20 + ((value - 1) & 15);
    while (i < ARRAY_SIZE(glyphs)) {
        glyphs[i++] = 2;
    }
    M_Put(56, row, glyphs, ARRAY_SIZE(glyphs), attribute);
}

static void M_Hp(const int16_t value)
{
    if (value != 0) {
        M_Put(61, 8, m_Enemy, ARRAY_SIZE(m_Enemy), TEXT_YELLOW);
        M_Bar(9, value, m_HpColors[value / 32]);
    } else {
        M_Put(61, 8, m_Blank + 5, 3, TEXT_WHITE);
        M_Put(56, 9, m_Blank, ARRAY_SIZE(m_Blank), TEXT_WHITE);
    }
}

RESULT Hud_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    HUD_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return FontAssets_LoadText(font, "　　×　　", allocator, &out->high_count);
}

void Hud_Begin(const HUD_ASSETS *const assets)
{
    ASSERT(m_Hud.assets == nullptr);
    ASSERT(assets != nullptr);
    memset(&m_Hud, 0, sizeof(m_Hud));
    m_Hud.assets = assets;
}

void Hud_End(void)
{
    memset(&m_Hud, 0, sizeof(m_Hud));
}

void Hud_DrawScores(const uint8_t score[8], const uint8_t high_score[8])
{
    ASSERT(m_Hud.assets != nullptr);
    for (size_t row = 0; row < 2; row++) {
        const uint8_t *const digits = row == 0 ? high_score : score;
        for (size_t i = 0; i < 8; i++) {
            m_Hud.score_row[i] = (uint8_t)(digits[7 - i] + 0xa0);
        }
        M_Put(56, 4 + row * 2, m_Hud.score_row, 8, TEXT_WHITE);
    }
}

void Hud_DrawLives(const uint8_t lives)
{
    ASSERT(m_Hud.assets != nullptr);
    const int8_t value = (int8_t)(uint8_t)(lives - 1);
    M_Icons(13, value, 0xd4, value < 6);
}

void Hud_DrawBombs(const uint8_t bombs)
{
    ASSERT(m_Hud.assets != nullptr);
    M_Icons(11, (int8_t)bombs, 0xd3, bombs <= 5);
}

void Hud_DrawPointItems(const uint8_t stage_count, const uint16_t extend_count)
{
    ASSERT(m_Hud.assets != nullptr);
    M_Count(16, stage_count, TEXT_WHITE);
    M_Count(15, extend_count, TEXT_CYAN);
}

bool Hud_DrawDream(const uint8_t dream)
{
    ASSERT(m_Hud.assets != nullptr);
    ASSERT(dream <= 128);
    const bool maximum = m_Hud.dream < 128 && dream >= 128;
    m_Hud.dream = dream;
    M_Bar(20, dream, m_DreamColors[dream / 16]);
    return maximum;
}

void Hud_DrawGraze(const uint16_t count)
{
    ASSERT(m_Hud.assets != nullptr);
    M_Count(18, count, TEXT_WHITE);
}

void Hud_DrawPower(const uint8_t power, const uint8_t shot_level)
{
    ASSERT(m_Hud.assets != nullptr);
    ASSERT(shot_level < ARRAY_SIZE(m_PowerColors));
    M_Bar(22, power, m_PowerColors[shot_level]);
}

void Hud_UpdateHp(const int16_t current, const int16_t maximum)
{
    ASSERT(m_Hud.assets != nullptr);
    int16_t target = 0;
    if (current > 0) {
        target = current >= maximum ? 128 : (int32_t)current * 128 / maximum;
        if (target < 128) {
            target++;
        }
    }
    if (m_Hud.hp < target) {
        m_Hud.hp++;
    }
    if (m_Hud.hp > target) {
        m_Hud.hp = target;
    }
    M_Hp(m_Hud.hp);
}

bool Hud_Draw(const HUD_VALUES *const values)
{
    ASSERT(m_Hud.assets != nullptr);
    ASSERT(values->character >= 0 && values->character < CHARACTER_COUNT);
    ASSERT(values->rank < ARRAY_SIZE(m_Ranks));
    M_Put(60, 3, m_HighScore, ARRAY_SIZE(m_HighScore), TEXT_YELLOW);
    M_Put(61, 5, m_Score, ARRAY_SIZE(m_Score), TEXT_YELLOW);
    Hud_DrawScores(values->score, values->high_score);
    const bool reimu = values->character == CHARACTER_REIMU;
    M_Put(57, 11, reimu ? m_Reigeki : m_Bomb, 2, TEXT_YELLOW);
    Hud_DrawBombs(values->bombs);
    Hud_DrawLives(values->lives);
    M_Put(57, 13, reimu ? m_Reimu : m_Player, 2, TEXT_YELLOW);
    Text_PutGaiji(58, 16, 0xe6, TEXT_YELLOW);
    M_Put(57, 15, m_Total, ARRAY_SIZE(m_Total), TEXT_CYAN);
    Hud_DrawPointItems(values->stage_point_items, values->extend_point_items);
    Text_PutGaiji(63, 19, 0xe7, TEXT_YELLOW);
    const bool dream_maximum = Hud_DrawDream(values->dream);
    Text_PutGaiji(58, 18, 0xe8, TEXT_YELLOW);
    Hud_DrawGraze(values->graze);
    M_Put(62, 21, reimu ? m_Reiryoku : m_Power, 2, TEXT_YELLOW);
    Hud_DrawPower(values->power, values->shot_level);
    const uint16_t attribute = values->rank == 0 //
        ? TEXT_GREEN
        : values->rank == 1 //
            ? TEXT_CYAN
            : values->rank == 2 //
                ? TEXT_MAGENTA
                : TEXT_RED;
    M_Put(57, 23, m_Ranks[values->rank], 7, attribute);
    M_Hp(0);
    return dream_maximum;
}
