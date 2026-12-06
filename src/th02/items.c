#include "th02/items.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/display/draw.h"
#include "th02/player.h"
#include "th02/score.h"
#include "th02/shots.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

static ITEMS m_Items;
const ITEMS *const g_Items = &m_Items;

typedef struct {
    int16_t left;
    int16_t top[2];
    uint16_t value;
    uint8_t state;
    uint8_t age;
} POINT_NUMBER;

#define POINT_NUMBER_COUNT 20

typedef struct {
    POINT_NUMBER slots[POINT_NUMBER_COUNT];
    uint8_t color;
    uint8_t operation;
    uint8_t operand;
} POINT_NUMBERS;

static POINT_NUMBERS m_PointNumbers;

static const uint16_t m_DigitPowers[] = { 1000, 100, 10, 1 };
static const int8_t m_DropSideY[] = { -80, -68, -56, -44, -32 };
static const int8_t m_DropCenterX[] = { -2, -1, 0, 1, 2 };
static const int8_t m_DropCenterY[] = { -56, -68, -80, -68, -56 };

static void M_Glyph(
    const POINT_NUMBER_FONT *const font, const int16_t left, const int16_t top,
    const uint8_t glyph, const uint8_t color)
{
    ASSERT(glyph < ARRAY_SIZE(font->rows));
    const int32_t column = left / 8 - (left % 8 < 0);
    const uint16_t scaled = (uint16_t)((uint16_t)top << 6);
    uint16_t offset = (uint16_t)(column + scaled + (scaled >> 2));
    const uint32_t shift = (uint16_t)left & 7;
    for (size_t row = 0; row < 8; row++) {
        const uint8_t bits = font->rows[glyph][row];
        Draw_MaskByte(offset, (uint8_t)(bits >> shift), color);
        if (shift != 0) {
            Draw_MaskByte(
                (uint32_t)offset + 1, (uint8_t)((uint32_t)bits << (8 - shift)),
                color);
        }
        offset = (uint16_t)(offset + 80);
        if ((int16_t)offset >= 32000) {
            offset -= 32000;
        }
    }
}

static void M_Digits(
    const POINT_NUMBER_FONT *const font, int16_t left, const int16_t top,
    uint16_t value)
{
    bool started = false;
    for (size_t digit = 0; digit < ARRAY_SIZE(m_DigitPowers); digit++) {
        const uint8_t glyph = (uint8_t)(value / m_DigitPowers[digit]);
        value %= m_DigitPowers[digit];
        if (glyph != 0 || started) {
            started = true;
            M_Glyph(font, left, top, glyph, m_PointNumbers.color);
        }
        left = Math16_Wrap(left + 8);
    }
    M_Glyph(font, left, top, 0, m_PointNumbers.color);
    M_Glyph(
        font, Math16_Wrap(left + 8), top, m_PointNumbers.operation,
        m_PointNumbers.color);
    M_Glyph(
        font, Math16_Wrap(left + 16), top, m_PointNumbers.operand,
        m_PointNumbers.color);
}

static void M_InitPointNumbers(void)
{
    memset(&m_PointNumbers, 0, sizeof(m_PointNumbers));
}

static void M_ResetPointNumbersStage(const uint8_t difficulty)
{
    for (size_t i = 0; i < POINT_NUMBER_COUNT; i++) {
        m_PointNumbers.slots[i].state = ENTITY_FREE;
    }
    m_PointNumbers.color = 15;
    switch (difficulty) {
    case DIFFICULTY_EASY:
    case DIFFICULTY_NORMAL:
        m_PointNumbers.operation = m_PointNumbers.operand = 12;
        break;
    case DIFFICULTY_HARD:
    case DIFFICULTY_LUNATIC:
    case SESSION_EXTRA_DIFFICULTY:
        m_PointNumbers.operation = 10;
        m_PointNumbers.operand = (uint8_t)(1u << (difficulty - 1));
        break;
    }
}

static void M_AddPointNumber(
    const int16_t left, const int16_t top, const uint16_t value)
{
    for (size_t i = 0; i < POINT_NUMBER_COUNT; i++) {
        POINT_NUMBER *const number = &m_PointNumbers.slots[i];
        if (number->state == ENTITY_FREE) {
            number->state = ENTITY_ACTIVE;
            number->age = 0;
            number->value = value;
            number->left = left;
            number->top[0] = number->top[1] = top;
            return;
        }
    }
}

static void M_InvalidatePointNumbers(void)
{
    ASSERT(g_PlayfieldPages->back < 2 && g_PlayfieldPages->front < 2);
    for (size_t i = 0; i < POINT_NUMBER_COUNT; i++) {
        POINT_NUMBER *const number = &m_PointNumbers.slots[i];
        if (number->state == ENTITY_FREE) {
            continue;
        }
        Background_Mark(
            g_PlayfieldPages->scroll, number->left,
            number->top[g_PlayfieldPages->back], 64, 8);
        if (number->state == ENTITY_REMOVE) {
            number->state = ENTITY_FREE;
        } else {
            number->top[g_PlayfieldPages->back] =
                number->top[g_PlayfieldPages->front];
        }
    }
}

static void M_UpdatePointNumbers(const POINT_NUMBER_FONT *const font)
{
    ASSERT(g_PlayfieldPages->back < 2);
    Draw_ChargerSetColor(m_PointNumbers.color);
    for (size_t i = 0; i < POINT_NUMBER_COUNT; i++) {
        POINT_NUMBER *const number = &m_PointNumbers.slots[i];
        if (number->state != ENTITY_ACTIVE) {
            continue;
        }
        if (number->age > 6) {
            number->top[g_PlayfieldPages->back] =
                Math16_Wrap(number->top[g_PlayfieldPages->back] - 1);
            if (number->age > 24) {
                number->state = ENTITY_REMOVE;
                continue;
            }
        }
        number->age++;
        int16_t top = Math16_Wrap(
            number->top[g_PlayfieldPages->back] + g_PlayfieldPages->scroll);
        if (top >= 400) {
            top -= 400;
        }
        M_Digits(font, number->left, top, number->value);
    }
    Draw_ChargerDisable();
}

static const uint8_t m_Ring[] = { 0, 1, 0, 1, 1, 0, 0, 1, 1, 0 };
static const uint8_t m_Sprites[] = { 68, 69, 70, 71, 87 };
static const int16_t m_Bonus[] = {
    1,   1,   2,   3,   4,    5,    6,    7,    8,    9,    10,
    20,  30,  40,  50,  60,   70,   80,   90,   100,  150,  200,
    250, 300, 350, 400, 450,  500,  550,  600,  650,  700,  750,
    800, 850, 900, 950, 1000, 1050, 1100, 1200, 1250, 1280,
};

static void M_PointNumber(const uint16_t value)
{
    M_AddPointNumber(
        Math16_Wrap(m_Items.current.x - 12), m_Items.current.y, value);
}

static void M_Score(const uint16_t value)
{
    m_Items.frame_score = (int32_t)((uint32_t)m_Items.frame_score + value);
}

static uint16_t M_Bonus(void)
{
    ASSERT(
        m_Items.overflow >= 0
        && m_Items.overflow < (int16_t)ARRAY_SIZE(m_Bonus));
    return (uint16_t)m_Bonus[m_Items.overflow];
}

static void M_CollectPower(const int16_t top)
{
    if (g_Player->power < 80) {
        Player_AddPower(1);
        Shots_SetWeaponLevel(Hud_DrawPower(g_Player->power));
        m_Items.overflow = 0;
        M_Score(1);
    } else {
        if (m_Items.overflow < 42) {
            m_Items.overflow++;
        }
        M_Score(M_Bonus());
        Performance_AddCollection(1);
    }
    Performance_AddCollection(1);
    M_PointNumber(M_Bonus());
}

static void M_CollectPoint(const int16_t top)
{
    m_Items.point_count = Math16_Wrap(m_Items.point_count + 1);
    uint16_t value;
    if (top <= 64) {
        Performance_AddCollection(8);
        value = 5120;
    } else {
        value = (uint16_t)(2800 - top * 7);
        Performance_AddCollection(value >= 2000 ? 4 : value >= 1000 ? 2 : 1);
    }
    M_PointNumber(value);
    M_Score(value);
}

static void M_CollectBomb(const int16_t top)
{
    if (g_Score->bombs < 5) {
        Score_GrantBomb();
        M_Score(1000);
        M_PointNumber(1000);
        Hud_DrawBombs(g_Score->bombs);
    } else {
        M_Score(6553);
        M_PointNumber(6553);
        Performance_AddCollection(16);
    }
}

static void M_CollectBigPower(const int16_t top)
{
    if (g_Player->power < 70) {
        Player_AddPower(10);
        M_Score(1);
        m_Items.overflow = 0;
    } else {
        m_Items.overflow =
            m_Items.overflow < 38 ? Math16_Wrap(m_Items.overflow + 5) : 42;
        Player_SetPower(80);
        M_Score(M_Bonus());
    }
    M_PointNumber(M_Bonus());
    Shots_SetWeaponLevel(Hud_DrawPower(g_Player->power));
}

static void M_CollectLife(const int16_t top)
{
    if (g_Score->lives < 5) {
        Score_GrantLife();
        Hud_DrawLives(g_Score->lives);
        Audio_PlayEffect(SOUND_EFFECT_EXTEND);
    }
}

static void (*m_Collectors[])(int16_t top) = {
    [ITEM_POWER] = M_CollectPower, [ITEM_POINT] = M_CollectPoint,
    [ITEM_BOMB] = M_CollectBomb,   [ITEM_BIG_POWER] = M_CollectBigPower,
    [ITEM_LIFE] = M_CollectLife,
};

static bool M_Collect(ITEM *const item)
{
    const int16_t top = m_Items.current.y;
    if (top < g_Player->current.y
        || top > Math16_Wrap(g_Player->current.y + 24)) {
        return false;
    }
    m_Collectors[item->kind](top);
    item->state = ENTITY_REMOVE;
    Audio_PlayEffect(SOUND_EFFECT_ITEM);
    Performance_CommitCollection();
    return true;
}

void Items_Init(void)
{
    memset(&m_Items, 0, sizeof(m_Items));
    M_InitPointNumbers();
}

void Items_BeginStage(const uint8_t difficulty)
{
    m_Items.ring_cursor = Random_RingU8Range(0, 8);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        m_Items.slots[i].state = ENTITY_FREE;
    }
    m_Items.point_count = 0;
    M_ResetPointNumbersStage(difficulty);
}

void Items_Add(const int16_t left, const int16_t top, int16_t kind)
{
    if (m_Items.big_power != 0 && kind < ITEM_BOMB) {
        m_Items.big_power--;
        kind = ITEM_BIG_POWER;
    }
    if (g_Score->lives == 5 && kind == ITEM_LIFE) {
        kind = ITEM_BOMB;
    }
    const ENTITY_POINT position = { left, Math16_Wrap((uint16_t)top << 4) };
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->state == ENTITY_FREE) {
            item->state = ENTITY_ACTIVE;
            item->kind = (uint8_t)kind;
            item->position[0] = item->position[1] = position;
            item->speed_y = -48;
            item->drift_x = item->age = 0;
            break;
        }
    }
}

void Items_AddRandom(const int16_t left, const int16_t top)
{
    if (m_Items.big_power != 0) {
        m_Items.big_power--;
        Items_Add(left, top, ITEM_BIG_POWER);
        return;
    }
    const uint8_t cycle = m_Items.cycle++;
    if (cycle % 3 != 0) {
        return;
    }
    int16_t kind;
    if (Random_RingU16Range(0, 512) == 18) {
        kind = ITEM_BOMB;
    } else {
        ASSERT(m_Items.ring_cursor < ARRAY_SIZE(m_Ring));
        kind = m_Ring[m_Items.ring_cursor];
    }
    Items_Add(left, top, kind);
    if (++m_Items.ring_cursor >= ARRAY_SIZE(m_Ring)) {
        m_Items.ring_cursor = 0;
    }
}

void Items_Drop(const int16_t left, const int16_t top, const bool last_life)
{
    const int zone = g_Player->current.x <= 128 //
        ? -1
        : g_Player->current.x <= 256 //
            ? 0
            : 1;
    const ENTITY_POINT position = { left, Math16_Wrap((uint16_t)top << 4) };
    size_t added = 0;
    bool big = true;
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->state != ENTITY_FREE) {
            continue;
        }
        item->state = ENTITY_ACTIVE;
        item->position[0] = item->position[1] = position;
        item->age = 0;
        uint8_t kind;
        if (last_life) {
            kind = ITEM_BIG_POWER;
        } else if (big && Random_RingU8() % (5 - added) == 0) {
            kind = ITEM_BIG_POWER;
            big = false;
        } else {
            kind = Random_RingU8() % 2;
        }
        item->kind = kind;
        item->speed_y = zone != 0 ? m_DropSideY[added] : m_DropCenterY[added];
        item->drift_x = zone != 0 ? zone * -2 : m_DropCenterX[added];
        if (++added == 5) {
            break;
        }
    }
}

void Items_Invalidate(void)
{
    ASSERT(g_PlayfieldPages->back < 2 && g_PlayfieldPages->front < 2);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->state == ENTITY_FREE) {
            continue;
        }
        const ENTITY_POINT position = item->position[g_PlayfieldPages->back];
        Background_Mark(
            g_PlayfieldPages->scroll, position.x, Math16_ToPixel(position.y),
            16, 16);
        item->position[g_PlayfieldPages->back] =
            item->position[g_PlayfieldPages->front];
        if (item->state == ENTITY_REMOVE) {
            item->state = ENTITY_FREE;
        }
    }
    M_InvalidatePointNumbers();
}

void Items_Update(
    const uint8_t difficulty, const PATTERN_BANK *const patterns,
    const POINT_NUMBER_FONT *const font)
{
    ASSERT(g_PlayfieldPages->back < 2);
    m_Items.frame = Math16_Wrap(m_Items.frame + 1);
    m_Items.frame_score = 0;
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items.slots[i];
        if (item->state != ENTITY_ACTIVE) {
            continue;
        }
        ENTITY_POINT *const position = &item->position[g_PlayfieldPages->back];
        if (item->speed_y <= 0) {
            position->x = Math16_Wrap(position->x + item->drift_x);
        }
        position->y = Math16_Wrap(position->y + item->speed_y);
        m_Items.current =
            (ENTITY_POINT) { position->x, Math16_ToPixel(position->y) };
        if (m_Items.current.y < 0) {
            m_Items.current.y = position->y = 0;
        } else if (m_Items.current.y >= 384) {
            item->state = ENTITY_REMOVE;
            Performance_CountDrop();
            continue;
        }
        if (m_Items.current.x <= 16 || m_Items.current.x >= 416) {
            item->state = ENTITY_REMOVE;
            continue;
        }
        item->age = Math16_Wrap(item->age + 1);
        item->speed_y = Math16_Wrap(item->speed_y + 1);
        if (g_Player->hit == 0
            && m_Items.current.x >= Math16_Wrap(g_Player->current.x - 8)
            && m_Items.current.x <= Math16_Wrap(g_Player->current.x + 24)
            && M_Collect(item)) {
            continue;
        }
        m_Items.current.y =
            Math16_Wrap(m_Items.current.y + g_PlayfieldPages->scroll);
        if (m_Items.current.y >= 400) {
            m_Items.current.y -= 400;
        }
        ASSERT(item->kind < ARRAY_SIZE(m_Sprites));
        const PATTERN *const pattern =
            &patterns->entries[m_Sprites[item->kind]];
        ASSERT(pattern->data != nullptr);
        Draw_SpriteRollTiny(pattern, m_Items.current.x, m_Items.current.y);
    }
    if (m_Items.frame_score != 0) {
        ASSERT(difficulty <= SESSION_EXTRA_DIFFICULTY);
        if (difficulty >= DIFFICULTY_HARD) {
            m_Items.frame_score =
                (int32_t)((uint32_t)m_Items.frame_score << (difficulty - 1));
        }
        Score_AddPoints((uint32_t)m_Items.frame_score);
    }
    M_UpdatePointNumbers(font);
}

void Items_BeginSession(const uint8_t stage)
{
    m_Items.big_power = (stage % 5) + 2;
}

void Items_ResetOverflow(void)
{
    m_Items.overflow = 10;
}
