#include "th03/collision.h"

#include "th03/display/palette.h"

#include "core/base/assert.h"

#include <string.h>

#define MAP_COLUMNS 18
#define MAP_HEIGHT 184
#define MAP_SIZE (MAP_COLUMNS * MAP_HEIGHT)
#define MAP_BASE 0x4ba0

static uint8_t m_Maps[2 * MAP_SIZE];
static MATH16_VECTOR m_LastHit;

static const uint8_t m_AliasSignals[] = { 2, 4, 8, 11, 15, 22, 0, 21 };
static const uint32_t m_AliasEnvironment = 4u | (UINT32_C(0x3761) << 16);
static const uint16_t m_AliasOptions[] = { 1, 0, 1, 63, 64, 63 };
static const char m_AliasMessage[] = "String reference out of range";
static const char m_AliasProgramSearch[] =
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

static uint8_t M_ReadScanAlias(const uint16_t address, const int16_t tone)
{
    if (address >= 0x2b2 && address < 0x2b4) {
        return 0xff;
    }
    if (address >= 0x2cc && address < 0x2d4) {
        return 0;
    }
    if (address >= 0x2d4 && address < 0x2d6) {
        return (uint8_t)((uint16_t)tone >> ((address - 0x2d4) * 8));
    }
    if (address >= 0x2d6 && address < 0x306) {
        uint8_t colors[16][3];
        Palette_DefaultColors(colors);
        const uint16_t at = address - 0x2d6;
        return colors[at / 3][at % 3];
    }
    if (address >= 0x316 && address < 0x596) {
        const uint16_t at = address - 0x316;
        return (uint8_t)((uint16_t)Math16_Sin(at / 2) >> ((at & 1) * 8));
    }
    if (address >= 0xf76 && address < 0x1076) {
        return 0;
    }
    if (address >= 0x1076 && address < 0x1078) {
        return address == 0x1076 ? 4 : 0;
    }
    if (address >= 0x1078 && address < 0x107a) {
        // Retain the startup allocation size in 1024-byte granules.
        return address == 0x1078 ? 158 : 0;
    }
    if (address >= 0x107a && address < 0x1094) {
        return 0;
    }
    if (address >= 0x1094 && address < 0x109c) {
        return m_AliasSignals[address - 0x1094];
    }
    if (address >= 0x109c && address < 0x10a0) {
        return (uint8_t)(UINT32_C(0xb8c) >> ((address - 0x109c) * 8));
    }
    if (address >= 0x10ba && address < 0x10c3) {
        return (uint8_t)"<notype>"[address - 0x10ba];
    }
    if (address >= 0x10c3 && address < 0x10cc) {
        return (uint8_t)"**BCCxh1"[address - 0x10c3];
    }
    if (address >= 0x10cc && address < 0x10d0) {
        // Preserve the reference console startup's allocated environment
        // pointer.
        return (uint8_t)(m_AliasEnvironment >> ((address - 0x10cc) * 8));
    }
    if (address >= 0x10d0 && address < 0x10dc) {
        const uint16_t at = address - 0x10d0;
        return (uint8_t)(m_AliasOptions[at / 2] >> ((at & 1) * 8));
    }
    if (address >= 0x10dc && address < 0x10dc + 3 * sizeof(m_AliasMessage)) {
        return (
            uint8_t)m_AliasMessage[(address - 0x10dc) % sizeof(m_AliasMessage)];
    }
    if (address >= 0x1136 && address < 0x1136 + sizeof(m_AliasProgramSearch)) {
        return (uint8_t)m_AliasProgramSearch[address - 0x1136];
    }
    LOG_FATAL("Unowned collision scan alias at 0x%04x", address);
}

static uint8_t M_Read(const uint16_t address, const int16_t tone)
{
    if (address >= MAP_BASE && address < MAP_BASE + 2 * MAP_SIZE) {
        return m_Maps[address - MAP_BASE];
    }
    return M_ReadScanAlias(address, tone);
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

void Collision_Rectangle(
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

void Collision_Vertical(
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

void Collision_Slope(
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
    uint16_t address = (uint16_t)(MAP_BASE + player * MAP_SIZE
                                  + (uint8_t)column * MAP_HEIGHT + top);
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
