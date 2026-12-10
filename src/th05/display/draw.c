#include "th05/display/draw.h"

#include "th05/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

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

typedef struct {
    uint8_t end;
    int8_t direction;
    int64_t x;
    int64_t step;
} POLYGON_EDGE;

// The point number glyphs: ten digits, then "×" and "2".
static const uint8_t m_PointDigits[12][8] = {
    { 0x00, 0x38, 0x44, 0x82, 0x82, 0x82, 0x44, 0x38 },
    { 0x00, 0x00, 0x00, 0x06, 0x7e, 0x00, 0x00, 0x00 },
    { 0x00, 0x0c, 0x3c, 0x00, 0x00, 0x06, 0x7e, 0x00 },
    { 0x06, 0x7e, 0x00, 0x06, 0x3c, 0x00, 0x03, 0xff },
    { 0x00, 0x7e, 0x5a, 0x7e, 0x42, 0x42, 0x7e, 0x00 },
    { 0x00, 0x7e, 0x08, 0x10, 0x7c, 0x24, 0x44, 0xff },
    { 0x00, 0x18, 0x7e, 0x00, 0x00, 0x24, 0x42, 0x00 },
    { 0x00, 0x20, 0x7e, 0x20, 0x20, 0x3c, 0x00, 0x00 },
    { 0x00, 0x04, 0x24, 0x22, 0x42, 0x41, 0x00, 0x00 },
    { 0x00, 0x10, 0x3e, 0x24, 0x26, 0x4a, 0x8e, 0x00 },
    { 0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81 },
    { 0x3c, 0x46, 0x46, 0x06, 0x3c, 0x60, 0xc1, 0xff },
};

// The eight spark cels, one byte per row.
static const uint8_t m_Sparks[8][8] = {
    { 0x10, 0x10, 0x10, 0x1f, 0xf8, 0x08, 0x08, 0x08 },
    { 0x40, 0x21, 0x12, 0x1c, 0x38, 0x48, 0x84, 0x02 },
    { 0x00, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x00 },
    { 0x00, 0x00, 0x24, 0x18, 0x18, 0x24, 0x00, 0x00 },
    { 0x40, 0x21, 0x12, 0x1c, 0x38, 0x48, 0x84, 0x02 },
    { 0x00, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x00 },
    { 0x00, 0x00, 0x24, 0x18, 0x18, 0x24, 0x00, 0x00 },
    { 0x3c, 0x42, 0x81, 0x99, 0x99, 0x81, 0x42, 0x3c },
};

// The compiled pellet: its eight rows and the lower half's shading.
static const uint8_t m_PelletTop[8] = {
    0x3c, 0x7e, 0xff, 0xff, 0xff, 0xff, 0x7e, 0x3c,
};

static const uint8_t m_PelletBottom[4] = { 0x01, 0x83, 0x7e, 0x3c };

static const uint32_t m_PlaneBases[4] = { 0xa8000, 0xb0000, 0xb8000, 0xe0000 };

static const uint16_t m_FontMasks[4][4] = {
    { 0x8888, 0x0000, 0x2222, 0x0000 },
    { 0x8888, 0x4444, 0x2222, 0x1111 },
    { 0xaaaa, 0x4444, 0xaaaa, 0x1111 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
};

static void M_Dot(
    const CLIP *const clip, const int32_t x, const int32_t y,
    const uint8_t color)
{
    if (x >= clip->left && x <= clip->right && y >= clip->top
        && y <= clip->bottom) {
        Draw_Pixel(x, y, color);
    }
}

static void M_CircleFour(
    const CLIP *const clip, const int16_t cx, const int16_t cy,
    const int16_t height, const int16_t x, const int16_t y, const bool inside,
    const uint8_t color)
{
    const int16_t top = Math16_Wrap(cy - y);
    const int16_t bottom = Math16_Wrap(cy + y);
    if (inside || y != 0) {
        M_Dot(clip, Math16_Wrap(cx - x), Math16_Wrap(top + clip->top), color);
        M_Dot(clip, Math16_Wrap(cx + x), Math16_Wrap(top + clip->top), color);
    }
    if (inside || bottom < height) {
        M_Dot(
            clip, Math16_Wrap(cx - x), Math16_Wrap(bottom + clip->top), color);
        M_Dot(
            clip, Math16_Wrap(cx + x), Math16_Wrap(bottom + clip->top), color);
    }
}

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

static void M_MaskGlyph(
    const uint8_t *const rows, const uint8_t height, const int16_t left,
    const int16_t top, const uint8_t color)
{
    const uint16_t shifted = (uint16_t)((uint16_t)top << 6);
    uint16_t address = (uint16_t)((left / 8 - (left % 8 < 0 ? 1 : 0)) + shifted
                                  + (shifted >> 2));
    const uint8_t shift = (uint16_t)left & 7;
    for (size_t y = 0; y < height; y++) {
        const uint16_t mask =
            (uint16_t)((rows[y] >> shift)
                       | ((uint16_t)(uint8_t)(rows[y] << (8 - shift)) << 8));
        M_ColorByte(address, (uint8_t)mask, 0, color);
        M_ColorByte((uint32_t)address + 1, (uint8_t)(mask >> 8), 0, color);
        address = (uint16_t)(address + 80);
        if (top > 400 - height && y + 1 == (size_t)(400 - top)) {
            address = (uint16_t)(address - 32000);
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

static void M_TinyPattern(
    const SUPER *const state, const int16_t left, const int16_t top,
    const uint8_t extent)
{
    const size_t stride = extent / 8;
    const size_t packet = 2 + extent * stride;
    const uint16_t origin =
        (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    const uint8_t shift = (uint16_t)left & 7;
    for (uint32_t offset = 0; offset + packet <= state->size;
         offset += packet) {
        if (M_SourceByte(state, offset) != 0x80) {
            return;
        }
        const uint8_t color = M_SourceByte(state, offset + 1) & 15;
        uint16_t address = origin;
        bool prefix = origin >= (400 - extent + 1) * 80;
        for (size_t y = 0; y < extent; y++) {
            for (size_t x = 0; x < extent; x++) {
                const uint8_t mask =
                    M_SourceByte(state, offset + 2 + y * stride + x / 8);
                if ((mask & (0x80u >> (x & 7))) != 0) {
                    const size_t dot = shift + x;
                    M_ColorByte(
                        (uint32_t)address + dot / 8,
                        (uint8_t)(0x80u >> (dot & 7)), 0, color);
                }
            }
            address = (uint16_t)(address + 80);
            if (prefix && address >= 32000) {
                address = (uint16_t)(address - 32000);
                prefix = false;
            }
        }
    }
}

static uint16_t M_Weight(uint16_t row, const uint8_t effect, const uint8_t y)
{
    if (effect == 1 || effect == 3) {
        row = (uint16_t)(row | (row << 1));
    }
    if (effect == 2 || effect >= 3) {
        const uint16_t expanded = (uint16_t)(row | (row << 1));
        const uint16_t added = (uint16_t)((row ^ expanded) << 1);
        row = expanded & (uint16_t)~added;
    }
    if (effect >= 4) {
        row &= m_FontMasks[effect - 4][y & 3];
    }
    return row;
}

static void M_WideGlyph(
    const TEXT_GLYPH *const glyph, const uint16_t origin, const uint8_t shift,
    const uint8_t color, const uint8_t effect)
{
    for (size_t y = 0; y < 16; y++) {
        const uint16_t row = M_Weight(glyph->rows[y], effect, y);
        const uint16_t aligned = row >> shift;
        const uint16_t address = (uint16_t)(origin + y * 80);
        M_ColorByte(address, (uint8_t)(aligned >> 8), 0, color);
        M_ColorByte((uint32_t)address + 1, (uint8_t)aligned, 0, color);
        M_ColorByte(
            (uint16_t)(address + 2),
            (uint8_t)((uint16_t)((row & 255) << 8) >> shift), 0, color);
    }
}

static bool M_PlaneAddress(
    const uint32_t address, uint8_t *const plane, uint16_t *const offset)
{
    for (uint8_t p = 0; p < 4; p++) {
        if (address >= m_PlaneBases[p] && address < m_PlaneBases[p] + 32768) {
            *plane = p;
            *offset = (uint16_t)(address - m_PlaneBases[p]);
            return true;
        }
    }
    return false;
}

static uint8_t M_CdgByte(
    const SPRITE_BANK *const bank, const uint16_t image, const uint32_t row,
    const size_t byte, const uint8_t plane)
{
    if (row >= bank->height) {
        return 0;
    }
    uint8_t value = 0;
    for (size_t bit = 0; bit < 8; bit++) {
        const size_t x = byte * 8 + bit;
        if (x >= bank->width) {
            break;
        }
        const SPRITE_PIXEL pixel =
            bank->pixels
                [((size_t)image * bank->height + bank->height - 1 - row)
                     * bank->width
                 + x];
        if (plane == 4 ? pixel.mask : (pixel.color & (1u << plane)) != 0) {
            value |= (uint8_t)(0x80u >> bit);
        }
    }
    return value;
}

static void M_CdgPass(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t plane, const bool combine,
    const uint8_t color)
{
    const uint32_t plane_offset = plane == 4 //
        ? 0
        : plane == 3 //
            ? 0x3800
            : plane * 0x800;
    const uint16_t segment =
        (uint16_t)(0xa800u + (uint16_t)top * 5u + plane_offset);
    const uint16_t x = combine //
        ? (uint16_t)left >> 3
        : (uint16_t)(left / 8 - (left % 8 < 0 ? 1 : 0));
    uint16_t destination = (uint16_t)(x + (bank->height - 1) * 80);
    uint32_t row = 0;
    do {
        for (size_t byte = 0; byte < ((size_t)bank->width + 7) / 8; byte++) {
            const uint8_t value = M_CdgByte(bank, image, row, byte, plane);
            const uint32_t address = (uint32_t)segment * 16
                + (uint16_t)(destination + (byte & ~(size_t)3)) + (byte & 3);
            uint8_t target;
            uint16_t offset;
            if (!M_PlaneAddress(address, &target, &offset)) {
                continue;
            }
            if (plane == 4) {
                M_ColorByte(offset, value, 0, color);
            } else {
                const uint8_t previous = combine
                    ? Video_ReadPlaneByte(g_Video->drawing_page, target, offset)
                    : 0;
                Video_WritePlaneByte(target, offset, previous | value);
            }
        }
        destination = (uint16_t)(destination - 80);
        row++;
    } while ((destination & 0x8000) == 0);
}

static uint8_t M_PolygonNext(
    const uint8_t start, const int8_t direction, const uint8_t count)
{
    return (uint8_t)((start + direction + count) % count);
}

static void M_PolygonEdge(
    POLYGON_EDGE *const edge, const MATH16_VECTOR *const points,
    const uint8_t count, uint8_t start, const bool clip)
{
    uint8_t end = M_PolygonNext(start, edge->direction, count);
    if (clip) {
        while (points[end].y < 0) {
            start = end;
            end = M_PolygonNext(end, edge->direction, count);
        }
    }
    int32_t x = points[start].x;
    int32_t y = points[start].y;
    if (clip && y < 0) {
        x += (int64_t)(points[end].x - x) * -y / (points[end].y - y);
        y = 0;
    }
    const int32_t height = points[end].y - y;
    edge->end = end;
    edge->x = (int64_t)x * 65536 + 32768;
    edge->step = (int64_t)Math16_Wrap(points[end].x - x) * 65536
        / (height == 0 ? 1 : height);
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

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(extent == 16 || extent == 32);
    const size_t size = (size_t)bank->width * bank->height / 8 * 5;
    const SUPER state = {
        .bytes = bank->bytes + image * size,
        .size = size,
    };
    M_TinyPattern(&state, left, top, extent);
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

void Draw_Sprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->layout == CDG_ALPHA_COLORS);
    M_CdgPass(bank, image, left, top, 4, true, 0);
    for (uint8_t plane = 0; plane < 4; plane++) {
        M_CdgPass(bank, image, left, top, plane, true, 0);
    }
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->layout != CDG_ALPHA);
    for (uint8_t plane = 0; plane < 4; plane++) {
        M_CdgPass(bank, image, left, top, plane, false, 0);
    }
}

void Draw_Mask(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t color)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->layout == CDG_ALPHA);
    M_CdgPass(bank, image, left, top, 4, false, color);
}

void Draw_DissolveMask(
    const uint8_t bytes[128], const int16_t left, const int16_t top,
    const uint8_t color)
{
    ASSERT(top >= 0 && top < 400);
    const uint16_t shifted = (uint16_t)((uint16_t)top << 6);
    uint16_t address = (uint16_t)((left / 8 - (left % 8 < 0 ? 1 : 0)) + shifted
                                  + (shifted >> 2));
    for (size_t y = 0; y < 32; y++) {
        for (size_t byte = 0; byte < 4; byte++) {
            M_ColorByte(
                (uint32_t)address + byte, bytes[y * 4 + byte], 0, color);
        }
        address = (uint16_t)(address + 80);
        if (top > 368 && y + 1 == (size_t)(400 - top)) {
            address = (uint16_t)(address - 32000);
        }
    }
}

void Draw_Text(
    const TEXT_GLYPH *const glyphs, const size_t count, const int16_t left,
    const int16_t top, const uint8_t color, const uint8_t effect,
    const uint16_t spacing, const bool fix_bold)
{
    ASSERT(effect < 8);
    const uint16_t shifted = (uint16_t)((uint16_t)top << 6);
    uint16_t origin = (uint16_t)(shifted + (shifted >> 2));
    uint16_t cursor = (uint16_t)left;
    for (size_t i = 0; i < count; i++) {
        const TEXT_GLYPH *const glyph = &glyphs[i];
        ASSERT(glyph->advance == 8 || glyph->advance == 16);
        origin = (uint16_t)(origin + (cursor >> 3));
        const uint8_t shift = cursor & 7;
        if (glyph->advance == 16) {
            M_WideGlyph(glyph, origin, shift, color, effect);
        } else if (glyph->selector != ' ') {
            for (size_t y = 0; y < 16; y++) {
                const uint16_t row = M_Weight(glyph->rows[y] >> 8, effect, y);
                const uint16_t rotated = M_Rotate(row, shift);
                const uint16_t address = (uint16_t)(origin + y * 80);
                const uint16_t spill = fix_bold && shift == 0
                    ? (uint16_t)(address - 1)
                    : (uint16_t)(address + 1);
                M_ColorByte(address, (uint8_t)rotated, 0, color);
                M_ColorByte(spill, (uint8_t)(rotated >> 8), 0, color);
            }
        }
        cursor =
            (uint16_t)(shift + (glyph->advance == 16 ? spacing : spacing >> 1));
    }
}

void Draw_GaijiString(
    const TEXT_GLYPH *const gaiji, const int16_t left, const int16_t top,
    const int16_t step, const uint8_t *const glyphs, const size_t count,
    const uint8_t color)
{
    uint16_t origin = (uint16_t)((uint16_t)top * 80u);
    uint16_t cursor = (uint16_t)left;
    for (size_t i = 0; i < count; i++) {
        origin = (uint16_t)(origin + (cursor >> 3));
        const uint8_t shift = cursor & 7;
        M_WideGlyph(&gaiji[glyphs[i]], origin, shift, color, 0);
        cursor = (uint16_t)(shift + step);
    }
}

void Draw_Polygon(
    const MATH16_VECTOR *const points, const uint8_t count, const uint8_t color)
{
    ASSERT(count >= 3 && count <= 10);
    ASSERT(points[count].x == points[0].x && points[count].y == points[0].y);
    int16_t top = points[0].y;
    int16_t bottom = top;
    int16_t left = points[0].x;
    int16_t right = left;
    uint8_t first = 0;
    uint8_t last = 0;
    for (uint8_t i = 1; i < count; i++) {
        if (points[i].y < top) {
            top = points[i].y;
            first = last = i;
        } else if (points[i].y == top) {
            last = i;
        }
        bottom = MAX(bottom, points[i].y);
        left = MIN(left, points[i].x);
        right = MAX(right, points[i].x);
    }
    if (top >= VIDEO_HEIGHT || bottom < 0 || left >= VIDEO_WIDTH || right < 0) {
        return;
    }
    if (first == 0 && last == count - 1) {
        first = last;
        last = 0;
    }
    POLYGON_EDGE a = { .direction = -1 };
    POLYGON_EDGE b = { .direction = 1 };
    M_PolygonEdge(&a, points, count, first, true);
    M_PolygonEdge(&b, points, count, last, true);
    int32_t y = MAX(top, 0);
    bottom = MIN(bottom, VIDEO_HEIGHT - 1);
    while (y <= bottom) {
        const int16_t end = MIN(points[a.end].y, points[b.end].y);
        const bool final = bottom <= end;
        const int32_t stop = final ? bottom : end - 1;
        for (int32_t row = y; row <= MAX(y, stop); row++) {
            const int32_t xa =
                (int32_t)(a.x >= 0 ? a.x / 65536 : -((-a.x + 65535) / 65536));
            const int32_t xb =
                (int32_t)(b.x >= 0 ? b.x / 65536 : -((-b.x + 65535) / 65536));
            const int32_t lo = MAX(0, MIN(xa, xb));
            const int32_t hi = MIN(VIDEO_WIDTH - 1, MAX(xa, xb));
            if (row >= 0 && row < VIDEO_HEIGHT) {
                for (int32_t x = lo; x <= hi; x++) {
                    Video_WritePixel(row * VIDEO_WIDTH + x, 15, color);
                }
            }
            a.x += a.step;
            b.x += b.step;
        }
        if (final) {
            break;
        }
        y = end;
        if (points[a.end].y == end) {
            M_PolygonEdge(&a, points, count, a.end, false);
        }
        if (points[b.end].y == end) {
            M_PolygonEdge(&b, points, count, b.end, false);
        }
    }
}

void Draw_Pixel(const int32_t x, const int32_t y, const uint8_t color)
{
    if (x >= 0 && x < VIDEO_WIDTH && y >= 0 && y < VIDEO_HEIGHT) {
        Video_WritePixel(y * VIDEO_WIDTH + x, 0, color);
    }
}

void Draw_BoxFill(
    const CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom, const uint8_t color)
{
    for (int32_t y = MAX(top, clip->top); y <= MIN(bottom, clip->bottom); y++) {
        for (int32_t x = MAX(left, clip->left); x <= MIN(right, clip->right);
             x++) {
            Draw_Pixel(x, y, color);
        }
    }
}

void Draw_Pattern(
    const BFNT *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->bits_per_pixel == 4);
    ASSERT(bank->width % 8 == 0 && bank->width > 0 && bank->height > 0);
    uint16_t origin = (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    const bool odd = (origin & 1) != 0;
    if (odd) {
        origin--;
    }
    SUPER state = {
        .bank = bank,
        .height = bank->height,
        .image = image,
        .enabled = 15,
    };
    const uint8_t width = bank->width / 8;
    const uint8_t shift = (uint16_t)left & 7;
    M_SuperPass(&state, origin, width, odd, shift, 0);
    for (uint8_t plane = 0; plane < 4; plane++) {
        state.enabled = (uint8_t)(1u << plane);
        state.color = state.enabled;
        M_SuperPass(&state, origin, width, odd, shift, 0);
    }
}

void Draw_ClippedPattern(
    const BFNT *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->bits_per_pixel == 4);
    ASSERT(bank->width % 8 == 0 && bank->width > 0 && bank->height > 0);
    const int32_t first_x = MAX(0, -(int32_t)left);
    const int32_t first_y = MAX(0, -(int32_t)top);
    const int32_t last_x = MIN(bank->width, VIDEO_WIDTH - (int32_t)left);
    const int32_t last_y = MIN(bank->height, VIDEO_HEIGHT - (int32_t)top);
    const size_t origin = (size_t)image * bank->width * bank->height;
    for (int32_t y = first_y; y < last_y; y++) {
        for (int32_t x = first_x; x < last_x; x++) {
            const uint8_t color =
                bank->pixels[origin + (size_t)y * bank->width + x];
            if (color != 0) {
                Draw_Pixel(left + x, top + y, color);
            }
        }
    }
}

void Draw_Circle(
    const CLIP *const clip, const MATH16_VECTOR center, const uint16_t radius,
    const uint8_t color)
{
    if (radius == 0) {
        return;
    }
    int16_t x = Math16_Wrap(radius);
    int16_t y = 0;
    int16_t error = x;
    const int16_t cy = Math16_Wrap(center.y - clip->top);
    const int16_t height = Math16_Wrap(clip->bottom - clip->top);
    if (Math16_Wrap(cy - x) > height || Math16_Wrap(cy + x) < 0
        || Math16_Wrap(center.x - x) > clip->right
        || Math16_Wrap(center.x + x) < clip->left) {
        return;
    }
    const bool inside = Math16_Wrap(cy - x) >= 0
        && Math16_Wrap(cy + x) <= height
        && Math16_Wrap(center.x - x) >= clip->left
        && Math16_Wrap(center.x + x) <= clip->right;
    do {
        M_CircleFour(clip, center.x, cy, height, x, y, inside, color);
        if (x != y || inside) {
            M_CircleFour(clip, center.x, cy, height, y, x, inside, color);
        }
        error = Math16_Wrap(error - y - 1);
        error = Math16_Wrap(error - y);
        if (error < 0) {
            x = Math16_Wrap(x - 1);
            error = Math16_Wrap(error + x);
            error = Math16_Wrap(error + x);
        }
        y = Math16_Wrap(y + 1);
    } while (x >= y);
}

void Draw_PointDigit(
    const int16_t left, const int16_t top, const uint8_t glyph,
    const uint8_t color)
{
    if (glyph < ARRAY_SIZE(m_PointDigits)) {
        M_MaskGlyph(m_PointDigits[glyph], 8, left, top, color);
    }
}

void Draw_Spark(
    const int16_t left, const int16_t top, const uint8_t cel,
    const uint8_t color)
{
    M_MaskGlyph(m_Sparks[cel & 7], 8, left, top, color);
}

void Draw_Pellet(
    const int16_t left, const int16_t top, const bool bottom,
    const uint8_t color)
{
    const uint8_t *const rows = bottom ? m_PelletBottom : m_PelletTop;
    const uint16_t shifted = (uint16_t)((uint16_t)top << 6);
    uint16_t address = (uint16_t)((left / 8 - (left % 8 < 0 ? 1 : 0)) + shifted
                                  + (shifted >> 2));
    if (bottom) {
        for (size_t y = 0; y < 6; y++) {
            address = (uint16_t)(address + 80);
            if (address >= 32000) {
                address = (uint16_t)(address - 32000);
            }
        }
        address = (uint16_t)(address - 240);
        if ((address & 0x8000) != 0) {
            address = (uint16_t)(address + 32000);
        }
    }
    const uint8_t shift = (uint16_t)left & 7;
    const size_t height = bottom ? 5 : 6;
    for (size_t y = 0; y < height; y++) {
        const uint8_t row = rows[bottom ? (y == 0 ? 0 : y - 1) : y];
        const uint16_t mask =
            (uint16_t)((row >> shift)
                       | ((uint16_t)(uint8_t)(row << (8 - shift)) << 8));
        M_ColorByte(address, (uint8_t)mask, 0, color);
        M_ColorByte((uint32_t)address + 1, (uint8_t)(mask >> 8), 0, color);
        address = (uint16_t)(address + 80);
        if (address >= 32000) {
            address = (uint16_t)(address - 32000);
        }
    }
}

void Draw_GatherPoint(
    const int16_t left, const int16_t top, const uint8_t color)
{
    ASSERT(top >= 0 && top < 400);
    M_MaskGlyph(m_PelletTop, 8, left, top, color);
}
