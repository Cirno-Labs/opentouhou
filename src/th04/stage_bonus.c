#include "th04/stage_bonus.h"

#include "th04/bullets.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/hud.h"
#include "th04/items.h"
#include "th04/performance.h"
#include "th04/score.h"
#include "th04/shots.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

static const char *const m_Labels[] = {
    "ＳＴＡＧＥ　Ｂｏｎｕｓ",
    "ＰＯＷＥＲ　×　　５０",
    "ＤＲＥＡＭ　Ｂｏｎｕｓ",
    "カスリ弾数　×　　５０",
    "ＰＯＩＮＴ　Ｂｏｎｕｓ　　　　　　×",
    "　　　ＴＯＴＡＬ",
    "　　　　　Ｂｏｍｂ　Ｅｘｔｅｎｄ！！",
    "ＡＬＬ　Ｃｌｅａｒ　　",
    "残り人数　×１００００",
    "残り人数　×３００００",
};

static const char *const m_Modifiers[] = {
    "悪霊ボス退治失敗！！　　　　　　　×　０．０",
    "プレイヤー数ペナルティ（初期６人）×　０．３",
    "プレイヤー数ペナルティ（初期５人）×　０．５",
    "プレイヤー数ペナルティ（初期４人）×　０．７",
    "コンティニューペナルティ（１回）　×　０．８",
    "コンティニューペナルティ（２回）　×　０．６",
    "コンティニューペナルティ（３回）　×　０．４",
    "難易度ボーナス（Ｅａｓｙ）　　　　×　０．５",
    "難易度ボーナス（Ｎｏｒｍａｌ）　　×　１．０",
    "難易度ボーナス（Ｈａｒｄ）　　　　×　１．２",
    "難易度ボーナス（Ｌｕｎａｔｉｃ）　×　１．４",
};

static const uint8_t m_ClearHeading[] = {
    0x4d, 0x4e, 0x4f, 2, 0x58, 0x59, 0x5a, 0x5b,
};

static const uint8_t m_AllHeading[] = {
    0x5c, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64,
};

static void M_Put(
    const int16_t column, const int16_t row, const uint8_t *const glyphs,
    const size_t limit)
{
    size_t count = 0;
    while (count < limit && glyphs[count] != 0) {
        count++;
    }
    Text_PutGaijiText(column, row, glyphs, count, TEXT_WHITE);
}

static void M_Value(const int16_t row, uint32_t value)
{
    uint8_t glyphs[8];
    uint32_t divisor = 1000000;
    uint16_t started = 0;
    for (size_t i = 0; i < 6; i++) {
        const uint32_t digit = value / divisor;
        value %= divisor;
        started |= (uint16_t)digit;
        glyphs[i] = started != 0 ? (uint8_t)(digit + 0xa0) : 2;
        divisor /= 10;
    }
    glyphs[6] = (uint8_t)(value + 0xa0);
    glyphs[7] = 0xa0;
    M_Put(34, row, glyphs, ARRAY_SIZE(glyphs));
}

static void M_Count(const int16_t row, uint16_t value)
{
    uint8_t glyphs[5];
    uint16_t divisor = 10000;
    uint16_t started = 0;
    for (size_t i = 0; i < 4; i++) {
        const uint16_t digit = value / divisor;
        value %= divisor;
        started |= digit;
        glyphs[i] = started != 0 ? (uint8_t)(digit + 0xa0) : 2;
        divisor /= 10;
    }
    glyphs[4] = (uint8_t)(value + 0xa0);
    M_Put(40, row, glyphs, ARRAY_SIZE(glyphs));
}

static void M_Factor(
    const STAGE_BONUS_ASSETS *const assets, const int16_t row,
    const uint8_t label, const uint8_t factor, uint32_t *const points)
{
    *points = *points * factor / 10u;
    Text_PutText(
        6, row, &assets->modifiers[label], factor < 10 ? TEXT_RED : TEXT_GREEN);
}

static void M_Modify(
    const STAGE_BONUS_ASSETS *const assets, const SESSION *const session,
    const bool boss_defeated, uint32_t *const points)
{
    if (!boss_defeated) {
        M_Factor(assets, 20, 0, 0, points);
        return;
    }
    switch (session->credit_lives) {
    case 6:
        M_Factor(assets, 18, 1, 3, points);
        break;
    case 5:
        M_Factor(assets, 18, 2, 5, points);
        break;
    case 4:
        M_Factor(assets, 18, 3, 7, points);
        break;
    }
    switch (g_Score->digits[0]) {
    case 1:
        M_Factor(assets, 19, 4, 8, points);
        break;
    case 2:
        M_Factor(assets, 19, 5, 6, points);
        break;
    case 3:
        M_Factor(assets, 19, 6, 4, points);
        break;
    }
    if (session->stage == STAGE_EXTRA) {
        return;
    }
    switch (session->options.rank) {
    case 0:
        M_Factor(assets, 20, 7, 5, points);
        break;
    case 1:
        M_Factor(assets, 20, 8, 10, points);
        break;
    case 2:
        M_Factor(assets, 20, 9, 12, points);
        break;
    case 3:
        M_Factor(assets, 20, 10, 14, points);
        break;
    }
}

static RESULT M_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    STAGE_BONUS_ASSETS *const out)
{
    MUST(Fonts_LoadText(font, m_Labels[0], allocator, &out->stage));
    MUST(Fonts_LoadText(font, m_Labels[1], allocator, &out->power));
    MUST(Fonts_LoadText(font, m_Labels[2], allocator, &out->dream));
    MUST(Fonts_LoadText(font, m_Labels[3], allocator, &out->graze));
    MUST(Fonts_LoadText(font, m_Labels[4], allocator, &out->point));
    MUST(Fonts_LoadText(font, m_Labels[5], allocator, &out->total));
    MUST(Fonts_LoadText(font, m_Labels[6], allocator, &out->bomb_extend));
    MUST(Fonts_LoadText(font, m_Labels[7], allocator, &out->all_clear));
    MUST(Fonts_LoadText(font, m_Labels[8], allocator, &out->lives[0]));
    MUST(Fonts_LoadText(font, m_Labels[9], allocator, &out->lives[1]));
    for (size_t i = 0; i < ARRAY_SIZE(m_Modifiers); i++) {
        MUST(Fonts_LoadText(
            font, m_Modifiers[i], allocator, &out->modifiers[i]));
    }
    return OK;
}

RESULT StageBonus_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    STAGE_BONUS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(font, allocator, out);
    if (!IS_OK(result)) {
        StageBonus_Free(out, allocator);
    }
    return result;
}

void StageBonus_Free(
    STAGE_BONUS_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    Fonts_FreeText(&assets->stage, allocator);
    Fonts_FreeText(&assets->power, allocator);
    Fonts_FreeText(&assets->dream, allocator);
    Fonts_FreeText(&assets->graze, allocator);
    Fonts_FreeText(&assets->point, allocator);
    Fonts_FreeText(&assets->total, allocator);
    Fonts_FreeText(&assets->bomb_extend, allocator);
    Fonts_FreeText(&assets->all_clear, allocator);
    for (size_t i = 0; i < ARRAY_SIZE(assets->lives); i++) {
        Fonts_FreeText(&assets->lives[i], allocator);
    }
    for (size_t i = 0; i < ARRAY_SIZE(assets->modifiers); i++) {
        Fonts_FreeText(&assets->modifiers[i], allocator);
    }
}

void StageBonus_AwardClear(
    const STAGE_BONUS_ASSETS *const assets, const STAGE stage,
    const bool boss_defeated)
{
    const SESSION *const session = g_Session;
    ASSERT(
        session->program == PROGRAM_MAIN && stage >= STAGE_ONE
        && stage <= STAGE_EXTRA);
    Palette_SetTone(60);
    M_Put(20, 4, m_ClearHeading, ARRAY_SIZE(m_ClearHeading));
    Text_PutText(6, 7, &assets->stage, TEXT_WHITE);
    Text_PutText(6, 9, &assets->power, TEXT_WHITE);
    Text_PutText(6, 11, &assets->dream, TEXT_WHITE);
    Text_PutText(6, 13, &assets->graze, TEXT_WHITE);
    Text_PutText(6, 16, &assets->point, TEXT_WHITE);
    Text_PutText(6, 21, &assets->total, TEXT_WHITE);
    Text_PutText(6, 22, &assets->bomb_extend, TEXT_YELLOW | TEXT_BLINK);
    uint16_t value = (uint16_t)(session->stage * 100 + 100);
    uint32_t points = value;
    M_Value(7, value);
    value = g_ShotPower->power * 5;
    points += value;
    M_Value(9, value);
    value = g_Items->dream_score;
    points += value;
    M_Value(11, value);
    value = (uint16_t)(g_Bullets->graze * 5u);
    points += value;
    M_Value(13, value);
    value = g_Items->stage_points;
    points *= value;
    M_Count(16, value);
    const uint32_t before = points;
    M_Modify(assets, session, boss_defeated, &points);
    M_Value(21, points);
    Score_Add(points);
    if (before >= 1200000) {
        Performance_Raise(4);
    } else if (before >= 800000) {
        Performance_Raise(2);
    } else if (before >= 500000) {
        Performance_Raise(1);
    } else if (before <= 100000) {
        Performance_Lower(2);
    } else if (before <= 200000) {
        Performance_Lower(1);
    }
    Session_SetResources(session->lives, (uint8_t)(session->bombs + 1));
    Hud_DrawBombs(session->bombs);
    if (session->misses <= stage) {
        Performance_Raise(2);
    }
    if (session->bombs_used <= stage * 2) {
        Performance_Raise(2);
    }
}

void StageBonus_AwardAllClear(
    const STAGE_BONUS_ASSETS *const assets, const bool boss_defeated)
{
    const SESSION *const session = g_Session;
    ASSERT(session->program == PROGRAM_MAIN);
    Palette_SetTone(60);
    Score_DisableExtends();
    M_Put(19, 4, m_AllHeading, ARRAY_SIZE(m_AllHeading));
    Text_PutText(6, 6, &assets->all_clear, TEXT_WHITE);
    Text_PutText(6, 8, &assets->power, TEXT_WHITE);
    Text_PutText(6, 10, &assets->dream, TEXT_WHITE);
    Text_PutText(6, 12, &assets->graze, TEXT_WHITE);
    const bool extra = session->stage == STAGE_EXTRA;
    Text_PutText(6, 14, &assets->lives[extra ? 1 : 0], TEXT_WHITE);
    Text_PutText(6, 17, &assets->point, TEXT_WHITE);
    Text_PutText(6, 21, &assets->total, TEXT_WHITE);
    uint16_t value = 1000;
    uint32_t points = value;
    M_Value(6, value);
    value = g_ShotPower->power * 5;
    points += value;
    M_Value(8, value);
    value = g_Items->dream_score;
    points += value;
    M_Value(10, value);
    value = (uint16_t)(g_Bullets->graze * 5u);
    points += value;
    M_Value(12, value);
    const uint16_t life_value = extra ? 3000 : 1000;
    value = (uint16_t)(session->lives * life_value - life_value);
    points += value;
    M_Value(14, value);
    value = g_Items->stage_points;
    points *= value;
    M_Count(17, value);
    M_Modify(assets, session, boss_defeated, &points);
    M_Value(21, points);
    Score_Add(points);
}
