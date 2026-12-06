#include "th03/collision.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

#define MAP_COLUMNS 18
#define MAP_HEIGHT 184
#define MAP_SIZE (MAP_COLUMNS * MAP_HEIGHT)
#define MAP_BASE 0x4ba0

// The CPU players' collision scan reads past the maps into the rest of the
// original data segment. These offsets into that segment and the values
// at them reproduce every byte the scan reaches.
enum {
    DS_ALL_ONES = 0x2b2,
    DS_ALL_ONES_END = 0x2b4,
    DS_LOW_ZEROS = 0x2cc,
    DS_PALETTE_TONE = 0x2d4,
    DS_DEFAULT_PALETTE = 0x2d6,
    DS_DEFAULT_PALETTE_END = 0x306,
    DS_SINE_TABLE = 0x316,
    DS_SINE_TABLE_END = 0x596,
    DS_HIGH_ZEROS = 0xf76,
    DS_RUNTIME_WORD = 0x1076,
    DS_HEAP_GRANULES = 0x1078,
    DS_RUNTIME_ZEROS = 0x107a,
    DS_SIGNALS = 0x1094,
    DS_SIGNALS_END = 0x109c,
    DS_RUNTIME_POINTER = 0x109c,
    DS_RUNTIME_POINTER_END = 0x10a0,
    DS_NO_TYPE_NAME = 0x10ba,
    DS_EXCEPTION_TAG = 0x10c3,
    DS_ENVIRONMENT = 0x10cc,
    DS_RUNTIME_WORDS = 0x10d0,
    DS_STRING_ERRORS = 0x10dc,
    DS_PROGRAM_SEARCH = 0x1136,
};

static uint8_t m_Maps[2 * MAP_SIZE];
static MATH16_VECTOR m_LastHit;

static const uint16_t m_RuntimeWord = 4;
static const uint16_t m_HeapGranules = 158;
static const uint8_t m_Signals[] = { 2, 4, 8, 11, 15, 22, 0, 21 };
static const uint32_t m_RuntimePointer = 0xb8c;
static const char m_NoTypeName[] = "<notype>";
static const char m_ExceptionTag[] = "**BCCxh1";
static const uint32_t m_Environment = 4u | (UINT32_C(0x3761) << 16);
static const uint16_t m_RuntimeWords[] = { 1, 0, 1, 63, 64, 63 };
static const char m_StringError[] = "String reference out of range";
static const char m_ProgramSearch[] =
    "PATH\0/\\\0\0.BAT\0.COM\0.EXE\0.BAT\0COMSPEC\0/c";

static int16_t M_Floor(const int16_t value, const int16_t divisor)
{
    return value / divisor - (value % divisor < 0);
}

static void M_Merge(const uint32_t index, const uint8_t pattern)
{
    ASSERT(index < sizeof(m_Maps));
    m_Maps[index] |= pattern;
}

static uint8_t M_Byte(const uint32_t value, const uint16_t at)
{
    return (uint8_t)(value >> (at * 8));
}

static uint8_t M_ReadDataSegment(const uint16_t address, const int16_t tone)
{
    if (address >= DS_ALL_ONES && address < DS_ALL_ONES_END) {
        return 0xff;
    }
    if (address >= DS_LOW_ZEROS && address < DS_PALETTE_TONE) {
        return 0;
    }
    if (address >= DS_PALETTE_TONE && address < DS_DEFAULT_PALETTE) {
        return M_Byte((uint16_t)tone, address - DS_PALETTE_TONE);
    }
    if (address >= DS_DEFAULT_PALETTE && address < DS_DEFAULT_PALETTE_END) {
        uint8_t colors[16][3];
        Palette_GetDefaultColors(colors);
        const uint16_t at = address - DS_DEFAULT_PALETTE;
        return colors[at / 3][at % 3];
    }
    if (address >= DS_SINE_TABLE && address < DS_SINE_TABLE_END) {
        const uint16_t at = address - DS_SINE_TABLE;
        return M_Byte((uint16_t)Math16_Sin(at / 2), at & 1);
    }
    if (address >= DS_HIGH_ZEROS && address < DS_RUNTIME_WORD) {
        return 0;
    }
    if (address >= DS_RUNTIME_WORD && address < DS_HEAP_GRANULES) {
        return M_Byte(m_RuntimeWord, address - DS_RUNTIME_WORD);
    }
    if (address >= DS_HEAP_GRANULES && address < DS_RUNTIME_ZEROS) {
        return M_Byte(m_HeapGranules, address - DS_HEAP_GRANULES);
    }
    if (address >= DS_RUNTIME_ZEROS && address < DS_SIGNALS) {
        return 0;
    }
    if (address >= DS_SIGNALS && address < DS_SIGNALS_END) {
        return m_Signals[address - DS_SIGNALS];
    }
    if (address >= DS_RUNTIME_POINTER && address < DS_RUNTIME_POINTER_END) {
        return M_Byte(m_RuntimePointer, address - DS_RUNTIME_POINTER);
    }
    if (address >= DS_NO_TYPE_NAME && address < DS_EXCEPTION_TAG) {
        return (uint8_t)m_NoTypeName[address - DS_NO_TYPE_NAME];
    }
    if (address >= DS_EXCEPTION_TAG && address < DS_ENVIRONMENT) {
        return (uint8_t)m_ExceptionTag[address - DS_EXCEPTION_TAG];
    }
    if (address >= DS_ENVIRONMENT && address < DS_RUNTIME_WORDS) {
        return M_Byte(m_Environment, address - DS_ENVIRONMENT);
    }
    if (address >= DS_RUNTIME_WORDS && address < DS_STRING_ERRORS) {
        const uint16_t at = address - DS_RUNTIME_WORDS;
        return M_Byte(m_RuntimeWords[at / 2], at & 1);
    }
    if (address >= DS_STRING_ERRORS
        && address < DS_STRING_ERRORS + 3 * sizeof(m_StringError)) {
        return (uint8_t)
            m_StringError[(address - DS_STRING_ERRORS) % sizeof(m_StringError)];
    }
    if (address >= DS_PROGRAM_SEARCH
        && address < DS_PROGRAM_SEARCH + sizeof(m_ProgramSearch)) {
        return (uint8_t)m_ProgramSearch[address - DS_PROGRAM_SEARCH];
    }
    LOG_FATAL("Unread data segment byte at 0x%04x", address);
}

static uint8_t M_Read(const uint16_t address, const int16_t tone)
{
    if (address >= MAP_BASE && address < MAP_BASE + 2 * MAP_SIZE) {
        return m_Maps[address - MAP_BASE];
    }
    return M_ReadDataSegment(address, tone);
}

void Collision_Init(void)
{
    memset(m_Maps, 0, sizeof(m_Maps));
    memset(&m_LastHit, 0, sizeof(m_LastHit));
}

MATH16_VECTOR Collision_GetLastHit(void)
{
    return m_LastHit;
}

void Collision_Clear(void)
{
    memset(m_Maps, 0, sizeof(m_Maps));
}

void Collision_MarkRectangle(
    const uint8_t player, const MATH16_VECTOR center, uint16_t width,
    const uint16_t height)
{
    ASSERT(player < 2);
    if (center.y < 0 || center.y >= 5888) {
        return;
    }
    int16_t top = M_Floor(center.y, 32) - height / 2;
    int16_t bottom = top + height;
    if (top < 0) {
        top = 0;
    }
    if (bottom >= MAP_HEIGHT) {
        bottom = MAP_HEIGHT - 1;
    }
    int16_t left = M_Floor(center.x, 32) - width / 2;
    if (left < 0) {
        const int16_t clipped = width + left;
        if (clipped <= 0) {
            return;
        }
        width = clipped;
        left = 0;
    }
    const uint8_t first = left & 7;
    uint16_t column = left / 8;
    int16_t remaining = width + first;
    uint8_t pattern = 0xffu >> first;
    if (remaining < 8) {
        pattern ^= 0xffu >> remaining;
    }
    while (true) {
        if (column >= MAP_COLUMNS) {
            return;
        }
        int16_t row = top;
        do {
            M_Merge(player * MAP_SIZE + column * MAP_HEIGHT + row, pattern);
            row += 4;
        } while (row < bottom);
        remaining -= 8;
        if (remaining <= 0) {
            return;
        }
        column++;
        pattern = remaining < 8 ? (uint8_t)~(0xffu >> remaining) : 0xff;
    }
}

void Collision_MarkColumn(
    const uint8_t player, const MATH16_VECTOR top, const uint16_t height)
{
    ASSERT(player < 2);
    if (top.x < 0 || top.x >= 4608 || top.y < 0 || top.y >= 5888) {
        return;
    }
    const uint16_t x = top.x / 32;
    const uint16_t y = top.y / 32;
    const uint16_t count =
        height == 0 || height > MAP_HEIGHT - y ? MAP_HEIGHT - y : height;
    for (uint16_t row = 0; row < count; row++) {
        M_Merge(
            player * MAP_SIZE + (x / 8) * MAP_HEIGHT + y + row,
            0x80u >> (x & 7));
    }
}

void Collision_MarkSlope(
    const uint8_t player, const int16_t left, const int16_t right,
    const uint8_t width)
{
    ASSERT(player < 2);
    const int16_t delta = Math16_Wrap(right - left);
    const uint16_t pattern =
        (width & 31) >= 8 ? 0xff : (uint8_t)~(0xffu >> (width & 31));
    for (int16_t row = 91; row > 0; row--) {
        const uint16_t x = row == 91
            ? (uint16_t)right
            : (uint16_t)Math16_Wrap(left + (int32_t)delta * row / 92);
        const uint16_t tile = x / 32;
        const uint8_t bit = tile & 7;
        const uint16_t mask = bit == 0
            ? pattern
            : (uint16_t)((pattern >> bit) | (pattern << (16 - bit)));
        const uint32_t index =
            player * MAP_SIZE + (tile / 8) * MAP_HEIGHT + row * 2 + 1;
        M_Merge(index, (uint8_t)mask);
        if ((mask >> 8) != 0) {
            M_Merge(index + MAP_HEIGHT, (uint8_t)(mask >> 8));
        }
    }
}

bool Collision_Query(
    const uint8_t player, const MATH16_VECTOR center, const uint16_t size,
    const int16_t tone, MATH16_VECTOR *const position)
{
    ASSERT(player < 2 && size != 0);
    const int16_t left = M_Floor(center.x, 32) - size / 2;
    int16_t top = M_Floor(center.y, 32) - size / 2;
    int16_t bottom = top + size;
    if (top < 0) {
        top = 0;
    } else if (bottom >= MAP_HEIGHT) {
        bottom = MAP_HEIGHT - 1;
    }
    const uint8_t first = (uint16_t)left & 7;
    int16_t column = M_Floor(left, 8);
    int16_t remaining = size + first;
    uint8_t pattern = 0xffu >> first;
    uint16_t stride = first;
    if (remaining <= 8) {
        pattern ^= 0xffu >> remaining;
    }
    // A negative first column uses an unsigned byte product and skips its
    // reads, retaining the bit offset instead of the normal column stride.
    const int32_t map_start = MAP_BASE + player * MAP_SIZE;
    uint16_t address =
        (uint16_t)(map_start + (uint8_t)column * MAP_HEIGHT + top);
    while (true) {
        if (column >= MAP_COLUMNS) {
            return false;
        }
        if (column >= 0) {
            uint8_t row = (uint8_t)top;
            stride = MAP_HEIGHT;
            do {
                if ((M_Read(address, tone) & pattern) != 0) {
                    m_LastHit.x = Math16_Wrap(column * 256);
                    m_LastHit.y = Math16_Wrap(top * 32);
                    *position = m_LastHit;
                    return true;
                }
                address++;
                stride--;
                row++;
            } while (row < (uint8_t)bottom);
        }
        column++;
        address = (uint16_t)(address + stride);
        remaining -= 8;
        if (remaining <= 0) {
            return false;
        }
        pattern = remaining < 8 ? (uint8_t)~(0xffu >> remaining) : 0xff;
    }
}
