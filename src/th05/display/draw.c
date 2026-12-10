#include "th05/display/draw.h"

#include "th05/display/video.h"

#include "core/base/assert.h"

#define M_PLAYFIELD_BYTE 4
#define M_PLAYFIELD_BYTES 48
#define M_BAND_ROWS 48
#define M_BAND_BYTES 22
#define M_BAND_RIGHT_BYTE 30

// The dissolve masks of the title's fade-in, four rows each.
static const uint16_t m_PictureMasks[4][4] = {
    { 0x0000, 0x1111, 0x0000, 0x4444 },
    { 0x8888, 0x1111, 0x2222, 0x4444 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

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

typedef struct {
    const BFNT *bank;
    const uint8_t *bytes;
    size_t size;
    uint16_t height;
    uint16_t image;
    uint16_t source;
    uint16_t destination;
    uint8_t enabled;
    uint8_t color;
} SUPER;

// Writes the picture's rows; mask covers 16 pixels from the aligned left,
// bits 7..0 the left byte, and is chosen per row.
static void M_Picture(
    const PI_IMAGE *const picture, const int16_t left, const int16_t top,
    const int16_t cel)
{
    const int32_t aligned = left / 8 * 8;
    for (int32_t y = 0; y < picture->height; y++) {
        const int32_t row =
            ((top + y) % VIDEO_HEIGHT + VIDEO_HEIGHT) % VIDEO_HEIGHT;
        const uint16_t mask = cel < 0 ? UINT16_MAX : m_PictureMasks[cel][y & 3];
        for (int32_t x = 0; x < picture->width; x++) {
            const int32_t px = aligned + x;
            const uint16_t bit = (uint16_t)((0x80u >> (x & 7)) << (x & 8));
            if (px >= 0 && px < VIDEO_WIDTH && (mask & bit) != 0) {
                Video_WritePixel(
                    row * VIDEO_WIDTH + px, 0,
                    picture->pixels[y * picture->width + x]);
            }
        }
    }
}

static uint16_t M_Rotate(const uint16_t word, const uint8_t shift)
{
    return shift == 0 //
        ? word
        : (uint16_t)((word >> shift) | (word << (16 - shift)));
}

static uint8_t M_PlanarByte(
    const BFNT *const bank, const uint16_t image, const uint32_t offset)
{
    const size_t count = (size_t)bank->width * bank->height;
    const size_t stride = count / 8;
    if (offset >= stride * 5) {
        return 0;
    }
    const size_t plane = offset / stride;
    const size_t first = (size_t)image * count + (offset % stride) * 8;
    uint8_t value = 0;
    for (size_t bit = 0; bit < 8; bit++) {
        const uint8_t pixel = bank->pixels[first + bit];
        if (plane == 0 ? pixel != 0 : (pixel & (1u << (plane - 1))) != 0) {
            value |= (uint8_t)(0x80u >> bit);
        }
    }
    return value;
}

static uint8_t M_SourceByte(const SUPER *const state, const uint32_t offset)
{
    if (state->bank != nullptr) {
        return M_PlanarByte(state->bank, state->image, offset);
    }
    return offset < state->size ? state->bytes[offset] : 0;
}

static uint16_t M_Take(SUPER *const state, const uint8_t count)
{
    uint16_t value = M_SourceByte(state, state->source);
    if (count == 2) {
        value |= (uint16_t)M_SourceByte(state, (uint32_t)state->source + 1)
            << 8;
    }
    state->source = (uint16_t)(state->source + count);
    return value;
}

static void M_Store(
    SUPER *const state, const uint8_t count, const uint16_t value,
    const bool advance)
{
    for (size_t byte = 0; byte < count; byte++) {
        M_ColorByte(
            (uint32_t)state->destination + byte, (uint8_t)(value >> (byte * 8)),
            (uint8_t)~state->enabled, state->color);
    }
    if (advance) {
        state->destination = (uint16_t)(state->destination + count);
    }
}

static void M_SuperPass(
    SUPER *const state, const uint16_t origin, const uint8_t width,
    const bool odd, const uint8_t shift, const uint16_t roll_row)
{
    state->destination = origin;
    const bool odd_width = (width & 1) != 0;
    const uint8_t words = (uint8_t)((width >> 1) - (odd && !odd_width ? 1 : 0));
    const int8_t stride = (int8_t)((odd ? (odd_width ? 79 : 78) : 80) - width);
    const uint16_t mask = (uint16_t)(255u >> shift);
    for (size_t row = 0; row < state->height; row++) {
        uint16_t carry = 0;
        if (odd) {
            const uint16_t first = M_Rotate(M_Take(state, 1), shift);
            carry = first >> 8;
            M_Store(state, 2, (uint16_t)((first & 255) << 8), true);
        }
        const uint16_t count = !odd && !odd_width && words == 0 ? 256 : words;
        for (size_t word = 0; word < count; word++) {
            const uint16_t value = M_Rotate(M_Take(state, 2), shift);
            const uint16_t low = value & mask;
            M_Store(state, 2, (uint16_t)((value & 0xff00) | low | carry), true);
            carry = (value & 255) ^ low;
        }
        if (odd_width != odd) {
            const uint16_t last = M_Rotate(M_Take(state, 1), shift);
            M_Store(state, 2, (uint16_t)(last | carry), true);
            if (!odd) {
                state->destination--;
            }
        } else {
            M_Store(state, 1, carry, false);
        }
        state->destination = (uint16_t)(state->destination + stride);
        if (row + 1 == roll_row) {
            state->destination = (uint16_t)(state->destination - 32000);
        }
    }
}

static void M_PackedMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t enabled, const uint8_t color, const bool roll)
{
    ASSERT(image < bank->count && bank->bytes != nullptr && plane < 5);
    ASSERT(bank->width % 8 == 0 && bank->width > 0 && bank->height > 0);
    ASSERT(!roll || (top >= -255 && top < 400));
    const size_t plane_size = (size_t)bank->width * bank->height / 8;
    uint16_t origin = (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    const bool odd = (origin & 1) != 0;
    if (odd) {
        origin--;
    }
    SUPER state = {
        .bytes = bank->bytes + image * plane_size * 5,
        .size = plane_size * 5,
        .height = bank->height,
        .source = (uint16_t)(plane * plane_size),
        .enabled = enabled,
        .color = color,
    };
    M_SuperPass(
        &state, origin, bank->width / 8, odd, (uint16_t)left & 7,
        roll ? 400 - top : 0);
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

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    M_PackedMask(bank, image, left, top, plane, 15, color, roll);
}

void Draw_Picture(
    const PI_IMAGE *const picture, const int16_t left, const int16_t top)
{
    M_Picture(picture, left, top, -1);
}

void Draw_MaskedPicture(
    const PI_IMAGE *const picture, const int16_t left, const int16_t top,
    const uint8_t cel)
{
    ASSERT(cel < 4);
    M_Picture(picture, left, top, cel);
}
