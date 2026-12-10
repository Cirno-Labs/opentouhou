#include "th05/display/draw.h"

#include "th05/display/video.h"

#include "core/base/assert.h"

#define M_PLAYFIELD_BYTE 4
#define M_PLAYFIELD_BYTES 48
#define M_BAND_ROWS 48
#define M_BAND_BYTES 22
#define M_BAND_RIGHT_BYTE 30

static void M_ColorByte(
    const uint32_t offset, const uint8_t mask, const uint8_t keep,
    const uint8_t color)
{
    for (size_t bit = 0; bit < 8; bit++) {
        if ((mask & (0x80u >> bit)) != 0) {
            Video_WritePixel((offset & 32767) * 8 + bit, keep, color);
        }
    }
}

static void M_FillBytes(
    const int16_t top, const uint16_t rows, const uint8_t first,
    const uint8_t count, const uint8_t color)
{
    ASSERT(top >= 0 && rows >= 1 && top + rows <= 400);
    for (uint16_t row = 0; row < rows; row++) {
        const uint32_t address = (uint32_t)(top + row) * 80 + first;
        for (uint8_t byte = 0; byte < count; byte++) {
            M_ColorByte(address + byte, 0xff, 0, color);
        }
    }
}

void Draw_CurveBullet(
    const uint8_t bytes[128], const int16_t left, const int16_t top,
    const uint8_t color)
{
    ASSERT(top >= 0 && top < 400);
    const uint8_t shift = (uint16_t)left & 7;
    uint16_t address = (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    bool rolls = address >= (400 - 32 + 1) * 80;
    for (size_t y = 0; y < 32; y++) {
        uint64_t row = 0;
        for (size_t byte = 0; byte < 4; byte++) {
            row = (row << 8) | bytes[y * 4 + byte];
        }
        row = (row << 8) >> shift;
        for (size_t byte = 0; byte < 5; byte++) {
            M_ColorByte(
                (uint32_t)address + byte, (uint8_t)(row >> (32 - byte * 8)), 0,
                color);
        }
        address = (uint16_t)(address + 80);
        if (rolls && address >= 32000) {
            address = (uint16_t)(address - 32000);
            rolls = false;
        }
    }
}

void Draw_BackdropRows(
    const int16_t top, const uint16_t count, const uint8_t color)
{
    M_FillBytes(top, count, M_PLAYFIELD_BYTE, M_PLAYFIELD_BYTES, color);
}

void Draw_Band(const int16_t top, const uint8_t color)
{
    M_FillBytes(top, M_BAND_ROWS, M_PLAYFIELD_BYTE, M_BAND_BYTES, color);
    M_FillBytes(top, M_BAND_ROWS, M_BAND_RIGHT_BYTE, M_BAND_BYTES, color);
}
