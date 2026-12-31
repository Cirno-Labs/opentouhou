#include "th05/point_number_pool.h"

#include "th05/background.h"
#include "th05/display/draw.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

#define M_WHITE_COUNT 200
#define M_YELLOW_COUNT 80

typedef enum {
    POINT_NUMBER_FREE,
    POINT_NUMBER_ALIVE,
    POINT_NUMBER_REMOVE,
} POINT_NUMBER_FLAG;

typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR center;
    int16_t previous_y;
    uint16_t width;
    uint8_t digits[5];
} POINT_NUMBER;

static const uint16_t m_Powers[] = { 10000, 1000, 100, 10 };

static struct {
    POINT_NUMBER slots[M_WHITE_COUNT + M_YELLOW_COUNT];
    uint16_t alive[M_WHITE_COUNT + M_YELLOW_COUNT + 1];
    uint16_t first_yellow;
    uint8_t white_cursor;
    uint8_t yellow_cursor;
    const POINT_NUMBER_ASSETS *assets;
    bool active;
} m_PointNumbers;

static uint16_t M_SetDigits(POINT_NUMBER *const number, uint16_t points)
{
    unsigned highest = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_Powers); i++) {
        const size_t digit = ARRAY_SIZE(m_Powers) - i;
        number->digits[digit] = (uint8_t)(points / m_Powers[i]);
        points %= m_Powers[i];
        if (number->digits[digit] != 0 && highest == 0) {
            highest = (unsigned)digit;
        }
    }
    number->digits[0] = (uint8_t)points;
    return (uint16_t)((highest + 2) * 8);
}

RESULT PointNumberPool_Load(VFS *const files, POINT_NUMBER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *glyphs;
    size_t glyphs_size;
    MUST(SpriteSheet_Load(
        files, "pointnum.bmp", 8, 8, &g_HeapAllocator, &glyphs, &glyphs_size));
    RESULT result = OK;
    if (glyphs_size != sizeof(out->digits)) {
        result = FAIL("Invalid pointnum.bmp size");
    } else {
        memcpy(out->digits, glyphs, sizeof(out->digits));
    }
    Mem_Free(glyphs);
    return result;
}

void PointNumberPool_Begin(const POINT_NUMBER_ASSETS *const assets)
{
    ASSERT(!m_PointNumbers.active);
    memset(&m_PointNumbers, 0, sizeof(m_PointNumbers));
    m_PointNumbers.assets = assets;
    m_PointNumbers.active = true;
}

void PointNumberPool_End(void)
{
    memset(&m_PointNumbers, 0, sizeof(m_PointNumbers));
}

void PointNumberPool_ResetStage(void)
{
    ASSERT(m_PointNumbers.active);
    memset(m_PointNumbers.slots, 0, sizeof(m_PointNumbers.slots));
}

void PointNumberPool_ResetCursors(void)
{
    ASSERT(m_PointNumbers.active);
    m_PointNumbers.white_cursor = 0;
    m_PointNumbers.yellow_cursor = 0;
}

void PointNumberPool_Add(
    const MATH16_VECTOR center, const uint16_t points, const bool yellow)
{
    ASSERT(m_PointNumbers.active);
    uint8_t *const cursor =
        yellow ? &m_PointNumbers.yellow_cursor : &m_PointNumbers.white_cursor;
    const uint8_t count = yellow ? M_YELLOW_COUNT : M_WHITE_COUNT;
    ASSERT(*cursor < count);
    POINT_NUMBER *const number =
        &m_PointNumbers.slots[(yellow ? M_WHITE_COUNT : 0) + *cursor];
    *cursor = *cursor == count - 1 ? 0 : *cursor + 1;
    number->flag = POINT_NUMBER_ALIVE;
    number->age = 0;
    number->center = center;
    number->width = M_SetDigits(number, points);
}

void PointNumberPool_Update(void)
{
    ASSERT(m_PointNumbers.active);
    m_PointNumbers.first_yellow = 0;
    size_t next = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_PointNumbers.slots); i++) {
        POINT_NUMBER *const number = &m_PointNumbers.slots[i];
        if (number->flag == POINT_NUMBER_FREE) {
            continue;
        }
        if (number->flag == POINT_NUMBER_REMOVE) {
            number->flag = POINT_NUMBER_FREE;
            continue;
        }
        number->previous_y = number->center.y;
        if (number->age >= 24) {
            number->center.y = Math16_Wrap(number->center.y - 8);
        }
        if (number->center.y <= -64) {
            number->flag = POINT_NUMBER_REMOVE;
            continue;
        }
        number->age++;
        if (number->age > 36) {
            number->flag = POINT_NUMBER_REMOVE;
            continue;
        }
        m_PointNumbers.alive[next++] = (uint16_t)(i + 1);
        if (i >= M_WHITE_COUNT && m_PointNumbers.first_yellow == 0) {
            m_PointNumbers.first_yellow = (uint16_t)(i + 1);
        }
    }
    m_PointNumbers.alive[next] = 0;
}

void PointNumberPool_Invalidate(void)
{
    ASSERT(m_PointNumbers.active);
    for (size_t i = 0; i < ARRAY_SIZE(m_PointNumbers.slots); i++) {
        const POINT_NUMBER *const number = &m_PointNumbers.slots[i];
        if (number->flag != POINT_NUMBER_FREE) {
            const MATH16_VECTOR center = {
                number->center.x,
                number->previous_y,
            };
            Background_Invalidate(center, number->width, 8);
        }
    }
}

static void M_DrawGlyph(
    const int16_t left, const int16_t top, const uint8_t glyph,
    const uint8_t color)
{
    ASSERT(glyph < ARRAY_SIZE(m_PointNumbers.assets->digits));
    Draw_PointDigit(left, top, m_PointNumbers.assets->digits[glyph], color);
}

void PointNumberPool_Draw(const bool scroll_active)
{
    ASSERT(m_PointNumbers.active);
    uint8_t color = 15;
    for (size_t i = 0; m_PointNumbers.alive[i] != 0; i++) {
        const uint16_t slot = m_PointNumbers.alive[i];
        ASSERT(slot <= ARRAY_SIZE(m_PointNumbers.slots));
        const POINT_NUMBER *const number = &m_PointNumbers.slots[slot - 1];
        if (slot == m_PointNumbers.first_yellow) {
            color = 11;
        }
        const uint16_t half = number->width / 2;
        int16_t left =
            Math16_Wrap(Math16_ToPixel(number->center.x) + 32 - half);
        int16_t top = Math16_ToPixel(Math16_Wrap(number->center.y + 192));
        if (scroll_active) {
            top = Math16_Wrap(top + g_Background->scroll_line);
        }
        if (top < 0) {
            top += 400;
        } else if (top >= 400) {
            top -= 400;
        }
        const int16_t highest = (int16_t)(half / 4) - 2;
        ASSERT(highest >= 0 && highest < (int16_t)ARRAY_SIZE(number->digits));
        for (int16_t digit = highest; digit >= 0; digit--) {
            M_DrawGlyph(left, top, number->digits[digit], color);
            left = Math16_Wrap(left + 8);
        }
        M_DrawGlyph(left, top, 0, color);
    }
}
