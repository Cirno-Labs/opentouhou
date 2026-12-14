#include "th05/display/draw.h"

#include "th05/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <stdlib.h>
#include <string.h>

#define M_PLAYFIELD_BYTE 4
#define M_PLAYFIELD_BYTES 48
#define M_BAND_ROWS 48
#define M_BAND_BYTES 22
#define M_BAND_RIGHT_BYTE 30
#define M_POLYGON_BUFFER 8
#define M_LEFT_OUT 1
#define M_RIGHT_OUT 2
#define M_TOP_OUT 4
#define M_BOTTOM_OUT 8

typedef struct {
    uint8_t end;
    int8_t direction;
    int64_t x;
    int64_t step;
} POLYGON_EDGE;

// The dissolve masks of the title's fade-in, four rows each.
static const uint16_t m_PictureMasks[4][4] = {
    { 0x0000, 0x1111, 0x0000, 0x4444 },
    { 0x8888, 0x1111, 0x2222, 0x4444 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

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

static const CLIP m_Stage = { 32, 16, 415, 383 };

static uint8_t M_Outcode(const MATH16_VECTOR p, const CLIP *const clip)
{
    const uint8_t horizontal = p.x < clip->left //
        ? M_LEFT_OUT
        : p.x > clip->right //
            ? M_RIGHT_OUT
            : 0;
    const uint8_t vertical = p.y < clip->top //
        ? M_TOP_OUT
        : p.y > clip->bottom //
            ? M_BOTTOM_OUT
            : 0;
    return horizontal | vertical;
}

static void M_Cut(
    MATH16_VECTOR *const p, const MATH16_VECTOR other, const CLIP *const clip)
{
    const uint8_t code = M_Outcode(*p, clip);
    if (code == 0) {
        return;
    }
    if ((code & (M_LEFT_OUT | M_RIGHT_OUT)) != 0) {
        const int32_t x = (code & M_LEFT_OUT) != 0 ? clip->left : clip->right;
        const int32_t dx = (int32_t)p->x - other.x;
        if (dx == 0) {
            return;
        }
        const int32_t y =
            other.y + (int64_t)(x - other.x) * (p->y - other.y) / dx;
        *p = (MATH16_VECTOR) { Math16_Wrap(x), Math16_Wrap(y) };
        if (y >= clip->top && y <= clip->bottom) {
            return;
        }
    }
    const int32_t y = p->y < clip->top ? clip->top : clip->bottom;
    const int32_t dy = (int32_t)p->y - other.y;
    if (dy != 0) {
        const int32_t x =
            other.x + (int64_t)(y - other.y) * (p->x - other.x) / dy;
        *p = (MATH16_VECTOR) { Math16_Wrap(x), Math16_Wrap(y) };
    }
}

static void M_Span(
    const CLIP *const clip, const int16_t left, const int16_t right,
    const int16_t y, const uint8_t color)
{
    const uint16_t height = (uint16_t)(clip->bottom - clip->top);
    if ((uint16_t)(y - clip->top) > height) {
        return;
    }
    int16_t lower = Math16_Wrap(left - clip->left);
    int16_t upper = Math16_Wrap(right - clip->left);
    if (lower < 0 && upper < 0) {
        return;
    }
    if (lower > upper) {
        const int16_t saved = lower;
        lower = upper;
        upper = saved;
    }
    lower = MAX(0, lower);
    upper = MIN(clip->right - clip->left, upper);
    if (Math16_Wrap(upper - lower) < 0) {
        return;
    }
    for (int32_t x = lower; x <= upper; x++) {
        Draw_Pixel(x + clip->left, y, color);
    }
}

// Where the edge through a point, moving by along and across towards the
// previous point, crosses the clip line at edge: a signed 32-bit product
// truncated by the 16-bit step, as IMUL and IDIV do.
static int16_t M_Cross(
    const int16_t edge, const int16_t from, const int16_t along,
    const int16_t across, const int16_t base)
{
    const int32_t product = (int32_t)Math16_Wrap(edge - from) * across;
    return Math16_Wrap(product / along + base);
}

static uint8_t M_ClipEdgesY(MATH16_VECTOR *const points, const uint8_t count)
{
    uint8_t out = M_POLYGON_BUFFER;
    MATH16_VECTOR previous = points[0];
    uint8_t last = M_Outcode((MATH16_VECTOR) { 32, previous.y }, &m_Stage);
    for (int16_t i = (int16_t)(count - 1); i >= 0; i--) {
        const MATH16_VECTOR point = points[i];
        if (point.x == previous.x && point.y == previous.y) {
            continue;
        }
        const int16_t dx = Math16_Wrap(previous.x - point.x);
        const int16_t dy = Math16_Wrap(previous.y - point.y);
        const uint8_t code =
            M_Outcode((MATH16_VECTOR) { 32, point.y }, &m_Stage);
        if (code != last && last != 0) {
            const int16_t edge =
                last == M_TOP_OUT ? m_Stage.top : m_Stage.bottom;
            if (edge != point.y) {
                const int16_t x = M_Cross(edge, point.y, dy, dx, point.x);
                points[--out] = (MATH16_VECTOR) { x, edge };
            }
        }
        if (code != last && code != 0) {
            const int16_t edge =
                code == M_TOP_OUT ? m_Stage.top : m_Stage.bottom;
            if (Math16_Wrap(dy + point.y) != edge) {
                const int16_t x = M_Cross(edge, point.y, dy, dx, point.x);
                points[--out] = (MATH16_VECTOR) { x, edge };
            }
        }
        if (code == 0) {
            points[--out] = point;
        }
        last = code;
        previous = point;
    }
    return out;
}

static uint8_t M_ClipEdgesX(MATH16_VECTOR *const points, uint8_t read)
{
    MATH16_VECTOR previous = points[M_POLYGON_BUFFER - 1];
    uint8_t last = M_Outcode((MATH16_VECTOR) { previous.x, 16 }, &m_Stage);
    uint8_t count = 0;
    while (read < M_POLYGON_BUFFER) {
        const MATH16_VECTOR point = points[read++];
        const int16_t dx = Math16_Wrap(previous.x - point.x);
        const int16_t dy = Math16_Wrap(previous.y - point.y);
        const uint8_t code =
            M_Outcode((MATH16_VECTOR) { point.x, 16 }, &m_Stage);
        if (code != last && last != 0) {
            const int16_t edge =
                last == M_LEFT_OUT ? m_Stage.left : m_Stage.right;
            if (edge != point.x) {
                const int16_t y = M_Cross(edge, point.x, dx, dy, point.y);
                points[count++] = (MATH16_VECTOR) { edge, y };
            }
        }
        if (code != last && code != 0) {
            const int16_t edge =
                code == M_LEFT_OUT ? m_Stage.left : m_Stage.right;
            if (Math16_Wrap(dx + point.x) != edge) {
                const int16_t y = M_Cross(edge, point.x, dx, dy, point.y);
                points[count++] = (MATH16_VECTOR) { edge, y };
            }
        }
        if (code == 0) {
            points[count++] = point;
        }
        last = code;
        previous = point;
    }
    return count;
}

// Clips in place as master.lib's polygon clip does with one buffer for its
// source and destination: the vertical pass writes down from the buffer's
// end, the horizontal pass reads that and writes up from its start.
static uint8_t M_ClipPolygon(MATH16_VECTOR *const points, const uint8_t count)
{
    int16_t left = points[count - 1].x;
    int16_t right = left;
    int16_t top = points[count - 1].y;
    int16_t bottom = top;
    for (uint8_t i = 0; i + 1 < count; i++) {
        left = MIN(left, points[i].x);
        right = MAX(right, points[i].x);
        top = MIN(top, points[i].y);
        bottom = MAX(bottom, points[i].y);
    }
    if (m_Stage.left > right || left > m_Stage.right || m_Stage.bottom < top
        || m_Stage.top > bottom) {
        return 0;
    }
    if (left >= m_Stage.left && right <= m_Stage.right && top >= m_Stage.top
        && bottom <= m_Stage.bottom) {
        return count;
    }
    const uint8_t first = M_ClipEdgesY(points, count);
    return first < M_POLYGON_BUFFER ? M_ClipEdgesX(points, first) : 0;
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

static void M_ColorByte(
    const uint32_t offset, const uint8_t mask, const uint8_t keep,
    const uint8_t color)
{
    Video_WriteBits((offset & 32767) * 8, mask, keep, color);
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

static const uint8_t m_LargeNibbles[16] = {
    0x00, 0x03, 0x0c, 0x0f, 0x30, 0x33, 0x3c, 0x3f,
    0xc0, 0xc3, 0xcc, 0xcf, 0xf0, 0xf3, 0xfc, 0xff,
};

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

static void M_LargeNibble(
    SUPER *const state, const uint8_t nibble, const uint8_t shift)
{
    const uint16_t value = M_Rotate(m_LargeNibbles[nibble], shift);
    const uint16_t destination = state->destination;
    M_Store(state, 2, value, false);
    state->destination = (uint16_t)(destination + 80);
    M_Store(state, 2, value, false);
    state->destination = (uint16_t)(destination + 1);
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
        bool prefix = extent != 8 && origin >= (400 - extent + 1) * 80;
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

void Draw_PackedPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const bool roll)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(bank->width % 8 == 0 && bank->width > 0 && bank->height > 0);
    ASSERT(!roll || (top >= -255 && top < 400));
    const size_t size = (size_t)bank->width * bank->height / 8 * 5;
    uint16_t origin = (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    const bool odd = (origin & 1) != 0;
    if (odd) {
        origin--;
    }
    SUPER state = {
        .bytes = bank->bytes + image * size,
        .size = size,
        .height = bank->height,
        .enabled = 15,
    };
    const uint8_t width = bank->width / 8;
    const uint8_t shift = (uint16_t)left & 7;
    const uint16_t roll_row = roll ? 400 - top : 0;
    M_SuperPass(&state, origin, width, odd, shift, roll_row);
    for (uint8_t plane = 0; plane < 4; plane++) {
        state.enabled = (uint8_t)(1u << plane);
        state.color = state.enabled;
        M_SuperPass(&state, origin, width, odd, shift, roll_row);
    }
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    M_PackedMask(bank, image, left, top, plane, 15, color, roll);
}

void Draw_PackedPatternErase(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t planes, const bool roll)
{
    M_PackedMask(bank, image, left, top, plane, planes & 15, 0, roll);
}

void Draw_PackedLargePattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(bank->width >= 8 && bank->width <= 2040 && bank->width % 8 == 0);
    ASSERT(bank->height > 0 && bank->height <= 255);
    const size_t size = (size_t)bank->width * bank->height / 8 * 5;
    const uint16_t origin =
        (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    const uint16_t row_bytes = bank->width / 8;
    const uint16_t row_advance = (uint16_t)(160 - row_bytes * 2);
    const uint8_t shift = (uint16_t)left & 7;
    SUPER state = {
        .bytes = bank->bytes + image * size,
        .size = size,
        .enabled = 15,
    };
    for (uint8_t plane = 0; plane < 5; plane++) {
        state.destination = origin;
        for (uint16_t row = 0; row < bank->height; row++) {
            for (uint16_t byte = 0; byte < row_bytes; byte++) {
                const uint8_t value = (uint8_t)M_Take(&state, 1);
                M_LargeNibble(&state, value >> 4, shift);
                M_LargeNibble(&state, value & 15, shift);
            }
            state.destination = (uint16_t)(state.destination + row_advance);
        }
        state.enabled = (uint8_t)(1u << plane);
        state.color = state.enabled;
    }
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(extent == 8 || extent == 16 || extent == 32);
    const size_t size = (size_t)bank->width * bank->height / 8 * 5;
    const SUPER state = {
        .bytes = bank->bytes + image * size,
        .size = size,
    };
    M_TinyPattern(&state, left, top, extent);
}

uint8_t Draw_PackedTinyColor(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const uint8_t extent, uint8_t color)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(extent == 8 || extent == 16 || extent == 32);
    const size_t size = (size_t)bank->width * bank->height / 8 * 5;
    const SUPER state = {
        .bytes = bank->bytes + image * size,
        .size = size,
    };
    const size_t packet = 2 + (size_t)extent * (extent / 8);
    for (uint32_t offset = 0; offset + packet <= size; offset += packet) {
        if (M_SourceByte(&state, offset) != 0x80) {
            break;
        }
        color = M_SourceByte(&state, offset + 1) & 15;
    }
    return color;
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
    const int32_t first = MAX(MAX(left, clip->left), 0);
    const int32_t last = MIN(MIN(right, clip->right), VIDEO_WIDTH - 1);
    const int32_t bottom_row = MIN(MIN(bottom, clip->bottom), VIDEO_HEIGHT - 1);
    if (first > last) {
        return;
    }
    for (int32_t y = MAX(MAX(top, clip->top), 0); y <= bottom_row; y++) {
        Video_FillPixels(
            (uint32_t)(y * VIDEO_WIDTH + first), (size_t)(last - first + 1),
            color);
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
    static const CLIP screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };
    Draw_WindowedPattern(&screen, bank, image, left, top);
}

void Draw_WindowedPattern(
    const CLIP *const clip, const BFNT *const bank, const uint16_t image,
    const int16_t left, const int16_t top)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->bits_per_pixel == 4);
    ASSERT(bank->width % 8 == 0 && bank->width > 0 && bank->height > 0);
    const int32_t first_x = MAX(0, clip->left - (int32_t)left);
    const int32_t first_y = MAX(0, clip->top - (int32_t)top);
    const int32_t last_x = MIN(bank->width, clip->right + 1 - (int32_t)left);
    const int32_t last_y = MIN(bank->height, clip->bottom + 1 - (int32_t)top);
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

void Draw_Line(
    const CLIP *const clip, MATH16_VECTOR from, MATH16_VECTOR to,
    const uint8_t color)
{
    if ((M_Outcode(from, clip) & M_Outcode(to, clip)) != 0) {
        return;
    }
    M_Cut(&from, to, clip);
    if ((M_Outcode(from, clip) | M_Outcode(to, clip)) != 0) {
        const MATH16_VECTOR saved = from;
        from = to;
        to = saved;
        M_Cut(&from, to, clip);
        if ((M_Outcode(from, clip) | M_Outcode(to, clip)) != 0) {
            return;
        }
    }
    if (from.x > to.x) {
        const MATH16_VECTOR saved = from;
        from = to;
        to = saved;
    }
    const int32_t dx = (int32_t)to.x - from.x;
    const int32_t dy = abs((int32_t)to.y - from.y);
    const int32_t direction = to.y < from.y ? -1 : 1;
    const uint32_t denominator = MAX(dx, dy);
    if (denominator == 0) {
        M_Dot(clip, from.x, from.y, color);
        return;
    }
    const uint32_t delta = (uint32_t)MIN(dx, dy) * 65536u / denominator;
    uint32_t phase = 32768;
    int32_t x = from.x;
    int32_t y = from.y;
    for (uint32_t i = 0; i <= denominator; i++) {
        M_Dot(clip, x, y, color);
        phase += delta;
        const int32_t carry = phase >> 16;
        phase &= 65535;
        if (dx > dy) {
            x++;
            y += direction * carry;
        } else if (dx < dy) {
            x += carry;
            y += direction;
        } else {
            x++;
            y += direction;
        }
    }
}

void Draw_CircleFill(
    const MATH16_VECTOR center, const uint16_t radius, const uint8_t color)
{
    Draw_ClippedCircleFill(&m_Stage, center, radius, color);
}

void Draw_ClippedCircleFill(
    const CLIP *const clip, const MATH16_VECTOR center, const uint16_t radius,
    const uint8_t color)
{
    if (radius == 0) {
        M_Dot(clip, center.x, center.y, color);
        return;
    }
    uint16_t x = radius;
    uint16_t y = 0;
    int16_t error = Math16_Wrap(radius);
    do {
        const int16_t outer_left = Math16_Wrap(center.x - x);
        const int16_t outer_right = Math16_Wrap(center.x + x);
        M_Span(clip, outer_left, outer_right, Math16_Wrap(center.y - y), color);
        M_Span(clip, outer_left, outer_right, Math16_Wrap(center.y + y), color);
        error = Math16_Wrap(error - ((int32_t)y * 2 + 1));
        if (error < 0) {
            const int16_t inner_left = Math16_Wrap(center.x - y);
            const int16_t inner_right = Math16_Wrap(center.x + y);
            const int16_t above = Math16_Wrap(center.y - x);
            const int16_t below = Math16_Wrap(center.y + x);
            M_Span(clip, inner_left, inner_right, above, color);
            M_Span(clip, inner_left, inner_right, below, color);
            x = (uint16_t)(x - 1);
            error = Math16_Wrap(error + (int32_t)x * 2);
        }
        y = (uint16_t)(y + 1);
    } while (x >= y);
}

bool Draw_StagePolygon(
    MATH16_VECTOR points[M_POLYGON_BUFFER], const uint8_t count,
    const uint8_t color)
{
    ASSERT(count >= 1 && count <= 4);
    const uint8_t clipped = M_ClipPolygon(points, count);
    if (clipped == 0) {
        return false;
    }
    if (clipped <= 2) {
        Draw_Line(&m_Stage, points[clipped - 1], points[0], color);
        return true;
    }
    MATH16_VECTOR closed[M_POLYGON_BUFFER + 1];
    memcpy(closed, points, clipped * sizeof(closed[0]));
    closed[clipped] = closed[0];
    int16_t top = closed[0].y;
    int16_t bottom = top;
    uint8_t first = 0;
    uint8_t last = 0;
    for (uint8_t i = 1; i < clipped; i++) {
        if (closed[i].y < top) {
            top = closed[i].y;
            first = last = i;
        } else if (closed[i].y == top) {
            last = i;
        }
        bottom = MAX(bottom, closed[i].y);
    }
    if (first == 0 && last == clipped - 1) {
        first = last;
        last = 0;
    }
    POLYGON_EDGE a = { .direction = -1 };
    POLYGON_EDGE b = { .direction = 1 };
    M_PolygonEdge(&a, closed, clipped, first, true);
    M_PolygonEdge(&b, closed, clipped, last, true);
    int32_t y = MAX(top, 0);
    bottom = MIN(bottom, VIDEO_HEIGHT - 1);
    while (y <= bottom) {
        const int16_t end = MIN(closed[a.end].y, closed[b.end].y);
        const bool final = bottom <= end;
        const int32_t stop = final ? bottom : end - 1;
        for (int32_t row = y; row <= MAX(y, stop); row++) {
            const int32_t xa =
                (int32_t)(a.x >= 0 ? a.x / 65536 : -((-a.x + 65535) / 65536));
            const int32_t xb =
                (int32_t)(b.x >= 0 ? b.x / 65536 : -((-b.x + 65535) / 65536));
            for (int32_t x = MIN(xa, xb); x <= MAX(xa, xb); x++) {
                Draw_Pixel(x, row, color);
            }
            a.x += a.step;
            b.x += b.step;
        }
        if (final) {
            break;
        }
        y = end;
        if (closed[a.end].y == end) {
            M_PolygonEdge(&a, closed, clipped, a.end, false);
        }
        if (closed[b.end].y == end) {
            M_PolygonEdge(&b, closed, clipped, b.end, false);
        }
    }
    return true;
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
