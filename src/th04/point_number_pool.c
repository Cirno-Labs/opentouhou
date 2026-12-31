#include "th04/point_number_pool.h"

#include "th04/background.h"
#include "th04/display/draw.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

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
    uint8_t digits[4];
    uint16_t width;
    uint8_t times_two;
} POINT_NUMBER;

static struct {
    POINT_NUMBER slots[400];
    uint16_t alive[401];
    uint16_t first_yellow;
    uint8_t white_cursor;
    uint8_t yellow_cursor;
    const POINT_NUMBER_ASSETS *assets;
    bool active;
} m_PointNumbers;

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
    const MATH16_VECTOR center, uint16_t points, const bool yellow,
    const bool times_two)
{
    ASSERT(m_PointNumbers.active);
    ASSERT(points >= 1 && points < 12000);
    uint8_t *const cursor =
        yellow ? &m_PointNumbers.yellow_cursor : &m_PointNumbers.white_cursor;
    ASSERT(*cursor < 200);
    POINT_NUMBER *const number =
        &m_PointNumbers.slots[(yellow ? 200 : 0) + *cursor];
    *cursor = *cursor == 199 ? 0 : *cursor + 1;
    number->flag = POINT_NUMBER_ALIVE;
    number->age = 0;
    number->center = center;
    number->width = 0;
    number->times_two = times_two;
    unsigned divisor = 1000;
    for (unsigned i = 4; i-- != 0;) {
        number->digits[i] = points / divisor;
        points %= divisor;
        divisor /= 10;
    }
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
        m_PointNumbers.alive[next++] = i + 1;
        if (i >= 200 && m_PointNumbers.first_yellow == 0) {
            m_PointNumbers.first_yellow = i + 1;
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
            Background_Invalidate(
                (MATH16_VECTOR) {
                    Math16_Wrap(
                        number->center.x + (number->times_two ? 128 : 0)),
                    number->previous_y,
                },
                number->width, 8);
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
        POINT_NUMBER *const number = &m_PointNumbers.slots[slot - 1];
        if (slot == m_PointNumbers.first_yellow) {
            color = 11;
        }
        int16_t left = Math16_ToPixel(number->center.x) + 12;
        int16_t top = Math16_ToPixel(Math16_Wrap(number->center.y + 192));
        if (scroll_active) {
            top = Math16_Wrap(top + g_Background->scroll_line);
        }
        if (top < 0) {
            top += 400;
        } else if (top >= 400) {
            top -= 400;
        }
        unsigned length = ARRAY_SIZE(number->digits);
        while (length != 0 && number->digits[length - 1] == 0) {
            left += 4;
            length--;
        }
        ASSERT(length != 0);
        for (unsigned digit = length; digit-- != 0;) {
            M_DrawGlyph(left, top, number->digits[digit], color);
            left += 8;
        }
        M_DrawGlyph(left, top, 0, color);
        left += 8;
        number->width = (length + 1) * 8;
        if (number->times_two != 0) {
            number->width += 16;
            M_DrawGlyph(left, top, 10, color);
            M_DrawGlyph(left + 8, top, 11, color);
        }
    }
}
