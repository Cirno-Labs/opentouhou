#include "th05/stage_bonus.h"

#include "th05/bullet_pool.h"
#include "th05/display/text.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/strings.h"

#include "core/base/utils.h"
#include "pc98/zun/palette.h"

#include <string.h>

// Draws the bonus tallies over the darkened playfield and adds them to the
// score. Scores count in units of ten points, as everywhere in MAIN.

static const STRING m_Labels[] = {
    STRING_BONUS_STAGE,       STRING_BONUS_DREAM,     STRING_BONUS_GRAZE,
    STRING_BONUS_POINT_ITEMS, STRING_BONUS_NO_MISS,   STRING_BONUS_NO_BOMB,
    STRING_BONUS_TOTAL,       STRING_BONUS_ALL_CLEAR, STRING_BONUS_LIVES,
    STRING_BONUS_POINT_TOTAL,
};

static const STRING m_Modifiers[] = {
    STRING_BONUS_BOSS_FAILED,        STRING_BONUS_PLAYERS_6,
    STRING_BONUS_PLAYERS_5,          STRING_BONUS_PLAYERS_4,
    STRING_BONUS_CONTINUES_1,        STRING_BONUS_CONTINUES_2,
    STRING_BONUS_CONTINUES_3,        STRING_BONUS_DIFFICULTY_EASY,
    STRING_BONUS_DIFFICULTY_NORMAL,  STRING_BONUS_DIFFICULTY_HARD,
    STRING_BONUS_DIFFICULTY_LUNATIC,
};

static const uint8_t m_ClearHeading[] = {
    0x4d, 0x4e, 0x4f, 0x02, 0x58, 0x59, 0x5a, 0x5b,
};

static const uint8_t m_AllHeading[] = {
    0x5c, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64,
};

// The miss and bomb counts at the previous bonus.
static struct {
    uint8_t misses;
    uint8_t bombs_used;
} m_StageBonus;

static void M_Value(const int16_t row, uint32_t value)
{
    uint8_t glyphs[8];
    uint32_t divisor = 1000000;
    uint16_t started = 0;
    for (int i = 0; i < 6; i++) {
        const uint32_t digit = value / divisor;
        value %= divisor;
        started |= (uint16_t)digit;
        glyphs[i] = started != 0 ? (uint8_t)(digit + 0xa0) : 2;
        divisor /= 10;
    }
    glyphs[6] = (uint8_t)(value + 0xa0);
    glyphs[7] = 0xa0;
    Text_PutGaijiText(34, row, glyphs, ARRAY_SIZE(glyphs), TEXT_WHITE);
}

static void M_Count(const int16_t row, uint16_t value)
{
    uint8_t glyphs[5];
    uint16_t divisor = 10000;
    uint16_t started = 0;
    for (int i = 0; i < 4; i++) {
        const uint16_t digit = value / divisor;
        value %= divisor;
        started |= digit;
        glyphs[i] = started != 0 ? (uint8_t)(digit + 0xa0) : 2;
        divisor /= 10;
    }
    glyphs[4] = (uint8_t)(value + 0xa0);
    Text_PutGaijiText(40, row, glyphs, ARRAY_SIZE(glyphs), TEXT_WHITE);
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
    const STAGE_BONUS_ASSETS *const assets, const uint8_t rank,
    const bool boss_defeated, uint32_t *const points)
{
    if (!boss_defeated) {
        M_Factor(assets, 20, 0, 0, points);
        return;
    }
    switch (g_Session->credit_lives) {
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
    if (rank <= 3) {
        static const uint8_t factors[] = { 5, 10, 12, 14 };
        M_Factor(assets, 20, (uint8_t)(7 + rank), factors[rank], points);
    }
}

// Compares the run's misses and bombs with the previous bonus's and shows
// the bonuses that apply.
static void M_Darken(
    const STAGE_BONUS_ASSETS *const assets, bool *const no_miss,
    bool *const no_bomb)
{
    const SESSION *const session = g_Session;
    *no_miss = session->misses == m_StageBonus.misses;
    m_StageBonus.misses = session->misses;
    *no_bomb = session->bombs_used == m_StageBonus.bombs_used && *no_miss;
    m_StageBonus.bombs_used = session->bombs_used;
    Palette_SetTone(60);
    if (*no_miss) {
        Text_PutText(6, 16, &assets->no_miss, TEXT_CYAN);
    }
    if (*no_bomb) {
        Text_PutText(6, 17, &assets->no_bomb, TEXT_CYAN);
    }
}

static RESULT M_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    STAGE_BONUS_ASSETS *const out)
{
    FONTS_TEXT *const labels[] = {
        &out->stage,   &out->dream,       &out->graze, &out->point_items,
        &out->no_miss, &out->no_bomb,     &out->total, &out->all_clear,
        &out->lives,   &out->point_total,
    };
    static_assert(ARRAY_SIZE(labels) == ARRAY_SIZE(m_Labels));
    for (size_t i = 0; i < ARRAY_SIZE(m_Labels); i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Labels[i]], allocator, labels[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Modifiers); i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Modifiers[i]], allocator, &out->modifiers[i]));
    }
    return OK;
}

RESULT StageBonus_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    STAGE_BONUS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return M_Load(font, allocator, out);
}

void StageBonus_Begin(void)
{
    memset(&m_StageBonus, 0, sizeof(m_StageBonus));
}

void StageBonus_AwardClear(
    const STAGE_BONUS_ASSETS *const assets, const uint8_t rank,
    const bool boss_defeated)
{
    bool no_miss = false;
    bool no_bomb = false;
    M_Darken(assets, &no_miss, &no_bomb);
    Text_PutGaijiText(
        20, 4, m_ClearHeading, ARRAY_SIZE(m_ClearHeading), TEXT_WHITE);
    Text_PutText(6, 8, &assets->stage, TEXT_WHITE);
    Text_PutText(6, 10, &assets->dream, TEXT_WHITE);
    Text_PutText(6, 12, &assets->graze, TEXT_WHITE);
    Text_PutText(6, 14, &assets->point_items, TEXT_WHITE);
    Text_PutText(6, 21, &assets->total, TEXT_WHITE);
    const uint16_t stage = (uint16_t)g_Session->stage;
    uint16_t value = (uint16_t)(stage * 100 + 100);
    uint32_t points = value;
    M_Value(8, value);
    value = (uint16_t)(g_ItemPool->dream * 10);
    points += value;
    M_Value(10, value);
    value = (uint16_t)(g_BulletPool->graze * 5u);
    points += value;
    M_Value(12, value);
    value = g_ItemPool->stage_points;
    points *= value;
    M_Count(14, value);
    value = (uint16_t)(stage * 5000 + 10000);
    if (no_miss) {
        points += value;
        M_Value(16, value);
    }
    if (no_bomb) {
        points += value;
        M_Value(17, value);
    }
    if (points >= 1200000) {
        Performance_Raise(4);
    } else if (points >= 800000) {
        Performance_Raise(2);
    } else if (points >= 500000) {
        Performance_Raise(1);
    } else if (points <= 100000) {
        Performance_Lower(2);
    } else if (points <= 200000) {
        Performance_Lower(1);
    }
    M_Modify(assets, rank, boss_defeated, &points);
    M_Value(21, points);
    Score_Add(points);
}

void StageBonus_AwardAllClear(
    const STAGE_BONUS_ASSETS *const assets, const uint8_t rank,
    const bool boss_defeated)
{
    bool no_miss = false;
    bool no_bomb = false;
    M_Darken(assets, &no_miss, &no_bomb);
    Score_DisableExtends();
    Text_PutGaijiText(
        19, 4, m_AllHeading, ARRAY_SIZE(m_AllHeading), TEXT_WHITE);
    Text_PutText(6, 6, &assets->all_clear, TEXT_WHITE);
    Text_PutText(6, 8, &assets->dream, TEXT_WHITE);
    Text_PutText(6, 10, &assets->graze, TEXT_WHITE);
    Text_PutText(6, 12, &assets->lives, TEXT_WHITE);
    Text_PutText(6, 14, &assets->point_items, TEXT_WHITE);
    Text_PutText(6, 18, &assets->point_total, TEXT_CYAN);
    Text_PutText(6, 21, &assets->total, TEXT_WHITE);
    uint16_t value = 1000;
    uint32_t points = value;
    M_Value(6, value);
    value = (uint16_t)(g_ItemPool->dream * 10);
    points += value;
    M_Value(8, value);
    value = (uint16_t)(g_BulletPool->graze * 5u);
    points += value;
    M_Value(10, value);
    value = (uint16_t)(g_Session->lives * 1000 - 1000);
    points += value;
    M_Value(12, value);
    value = g_ItemPool->stage_points;
    points *= value;
    M_Count(14, value);
    if (no_miss) {
        points += 50000;
        M_Value(16, 50000);
    }
    if (no_bomb) {
        points += 50000;
        M_Value(17, 50000);
    }
    const uint32_t extra = g_ItemPool->extend_points * 250u;
    points += extra;
    M_Value(18, extra);
    M_Modify(assets, rank, boss_defeated, &points);
    M_Value(21, points);
    Score_Add(points);
}
