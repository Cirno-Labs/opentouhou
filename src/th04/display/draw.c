#include "th04/display/draw.h"

#include "th04/display/patterns.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <stdlib.h>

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

typedef struct {
    uint8_t end;
    int8_t direction;
    int64_t x;
    int64_t step;
} POLYGON_EDGE;

static const uint32_t m_PlaneBases[4] = { 0xa8000, 0xb0000, 0xb8000, 0xe0000 };
static const CLIP m_StageClip = { 32, 16, 415, 383 };

static const uint8_t m_LargeNibbles[16] = {
    0x00, 0x03, 0x0c, 0x0f, 0x30, 0x33, 0x3c, 0x3f,
    0xc0, 0xc3, 0xcc, 0xcf, 0xf0, 0xf3, 0xfc, 0xff,
};

static const int8_t m_WaveSine[256] = {
    0,    3,    6,    9,    12,   15,   18,   21,   24,   28,   31,   34,
    37,   40,   43,   46,   48,   51,   54,   57,   60,   63,   65,   68,
    71,   73,   76,   78,   81,   83,   85,   88,   90,   92,   94,   96,
    98,   100,  102,  104,  106,  108,  109,  111,  112,  114,  115,  117,
    118,  119,  120,  121,  122,  123,  124,  124,  125,  126,  126,  127,
    127,  127,  127,  127,  127,  127,  127,  127,  127,  127,  126,  126,
    125,  124,  124,  123,  122,  121,  120,  119,  118,  117,  115,  114,
    112,  111,  109,  108,  106,  104,  102,  100,  98,   96,   94,   92,
    90,   88,   85,   83,   81,   78,   76,   73,   71,   68,   65,   63,
    60,   57,   54,   51,   48,   46,   43,   40,   37,   34,   31,   28,
    24,   21,   18,   15,   12,   9,    6,    3,    0,    -3,   -6,   -9,
    -12,  -15,  -18,  -21,  -24,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
    -48,  -51,  -54,  -57,  -60,  -63,  -65,  -68,  -71,  -73,  -76,  -78,
    -81,  -83,  -85,  -88,  -90,  -92,  -94,  -96,  -98,  -100, -102, -104,
    -106, -108, -109, -111, -112, -114, -115, -117, -118, -119, -120, -121,
    -122, -123, -124, -124, -125, -126, -126, -127, -127, -127, -127, -127,
    -127, -127, -127, -127, -127, -127, -126, -126, -125, -124, -124, -123,
    -122, -121, -120, -119, -118, -117, -115, -114, -112, -111, -109, -108,
    -106, -104, -102, -100, -98,  -96,  -94,  -92,  -90,  -88,  -85,  -83,
    -81,  -78,  -76,  -73,  -71,  -68,  -65,  -63,  -60,  -57,  -54,  -51,
    -48,  -46,  -43,  -40,  -37,  -34,  -31,  -28,  -24,  -21,  -18,  -15,
    -12,  -9,   -6,   -3,
};

static const uint16_t m_WaveEdges[16] = {
    0,      0x0080, 0x00c0, 0x00e0, 0x00f0, 0x00f8, 0x00fc, 0x00fe,
    0x00ff, 0x80ff, 0xc0ff, 0xe0ff, 0xf0ff, 0xf8ff, 0xfcff, 0xfeff,
};

static bool M_StageRange(
    int16_t *const first, int16_t *const last, const int16_t origin,
    const int16_t extent)
{
    if (*first > *last) {
        const int16_t saved = *first;
        *first = *last;
        *last = saved;
    }
    int16_t lower = Math16_Wrap(*first - origin);
    int16_t upper = Math16_Wrap(*last - origin);
    if (upper < 0) {
        return false;
    }
    lower = MAX(lower, 0);
    upper = MIN(upper, extent);
    if (Math16_Wrap(upper - lower) < 0) {
        return false;
    }
    *first = Math16_Wrap(lower + origin);
    *last = Math16_Wrap(upper + origin);
    return true;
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

static uint8_t M_Outcode(const MATH16_VECTOR p, const CLIP *const clip)
{
    const uint8_t horizontal = p.x < clip->left //
        ? 1
        : p.x > clip->right //
            ? 2
            : 0;
    const uint8_t vertical = p.y < clip->top //
        ? 4
        : p.y > clip->bottom //
            ? 8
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
    if ((code & 3) != 0) {
        const int32_t x = (code & 1) != 0 ? clip->left : clip->right;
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

static void M_Dot(
    const CLIP *const clip, const int32_t x, const int32_t y,
    const uint8_t color)
{
    if (x >= clip->left && x <= clip->right && y >= clip->top
        && y <= clip->bottom) {
        Draw_Pixel(x, y, color);
    }
}

static bool M_RoundClip(
    int16_t *const first, int16_t *const last, const int16_t origin,
    const int16_t extent)
{
    if (*first > *last) {
        const int16_t swap = *first;
        *first = *last;
        *last = swap;
    }
    const int16_t end = Math16_Wrap(*last - origin);
    if (end < 0) {
        return false;
    }
    *first = MAX(0, Math16_Wrap(*first - origin));
    *last = MIN(end, extent);
    if (*last < *first) {
        return false;
    }
    *first += origin;
    *last += origin;
    return true;
}

static void M_RoundBox(
    const CLIP *const clip, int16_t left, int16_t top, int16_t right,
    int16_t bottom, const uint8_t color)
{
    if (M_RoundClip(&left, &right, clip->left, clip->right - clip->left)
        && M_RoundClip(&top, &bottom, clip->top, clip->bottom - clip->top)) {
        Draw_BoxFill(clip, left, top, right, bottom, color);
    }
}

static void M_RoundLine(
    const CLIP *const clip, int16_t left, int16_t right, const int16_t y,
    const uint8_t color)
{
    if ((uint16_t)Math16_Wrap(y - clip->top) <= clip->bottom - clip->top
        && M_RoundClip(&left, &right, clip->left, clip->right - clip->left)) {
        Draw_BoxFill(clip, left, y, right, y, color);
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
    Video_WriteBits((offset & 32767) * 8, mask, keep, color);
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
        row &= Patterns_GetMask(PATTERN_FONT, effect - 4, y);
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

static bool M_Selected(const uint16_t mask, const size_t x)
{
    return (mask & ((0x80u >> (x & 7)) << ((x & 8) != 0 ? 8 : 0))) != 0;
}

static void M_Picture(
    const PI_IMAGE *const picture, const uint16_t sx, const uint16_t sy,
    const uint16_t width, const uint16_t height, const int16_t left,
    const int16_t top, const uint16_t mask)
{
    ASSERT(sx + width <= picture->width && sy + height <= picture->height);
    const int32_t aligned = left / 8 * 8;
    for (size_t y = 0; y < height; y++) {
        const int32_t row = ((top + (int32_t)y) % 400 + 400) % 400;
        for (size_t x = 0; x < width; x++) {
            const int32_t px = aligned + (int32_t)x;
            if (px >= 0 && px < VIDEO_WIDTH && M_Selected(mask, x)) {
                Video_WritePixel(
                    row * VIDEO_WIDTH + px, 0,
                    picture->pixels[(sy + y) * picture->width + sx + x]);
            }
        }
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

void Draw_StageBoxFill(
    int16_t left, int16_t top, int16_t right, int16_t bottom,
    const uint8_t color)
{
    if (M_StageRange(&left, &right, 32, 383)
        && M_StageRange(&top, &bottom, 16, 367)) {
        Draw_BoxFill(&m_StageClip, left, top, right, bottom, color);
    }
}

void Draw_StageVerticalLine(
    const int16_t x, int16_t top, int16_t bottom, const uint8_t color)
{
    if (x >= 32 && x <= 415 && M_StageRange(&top, &bottom, 16, 367)) {
        Draw_BoxFill(&m_StageClip, x, top, x, bottom, color);
    }
}

void Draw_RoundBoxFill(
    const CLIP *const clip, int16_t left, int16_t top, int16_t right,
    int16_t bottom, uint16_t radius, const uint8_t color)
{
    ASSERT(clip->left >= 0 && clip->left <= clip->right);
    ASSERT(clip->right < VIDEO_WIDTH);
    ASSERT(clip->top >= 0 && clip->top <= clip->bottom);
    ASSERT(clip->bottom < VIDEO_HEIGHT);
    if (left > right) {
        const int16_t swap = left;
        left = right;
        right = swap;
    }
    if (top > bottom) {
        const int16_t swap = top;
        top = bottom;
        bottom = swap;
    }
    radius = MIN(radius, (uint16_t)(right - left) >> 1);
    radius = MIN(radius, (uint16_t)(bottom - top) >> 1);
    if (radius == 0) {
        M_RoundBox(clip, left, top, right, bottom, color);
        return;
    }
    top += radius;
    bottom -= radius;
    if (bottom - 1 >= top + 1) {
        M_RoundBox(clip, left, top + 1, right, bottom - 1, color);
    }
    left += radius;
    right -= radius;
    uint16_t x = radius;
    uint16_t y = 0;
    int16_t decision = (int16_t)radius;
    do {
        M_RoundLine(clip, left - x, right + x, top - y, color);
        M_RoundLine(clip, left - x, right + x, bottom + y, color);
        decision = Math16_Wrap(decision - (y * 2 + 1));
        if (decision < 0) {
            M_RoundLine(clip, left - y, right + y, top - x, color);
            M_RoundLine(clip, left - y, right + y, bottom + x, color);
            x--;
            decision = Math16_Wrap(decision + x * 2);
        }
        y++;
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

void Draw_StagePoint(const MATH16_VECTOR point, const uint8_t color)
{
    if (point.x >= 32 && point.x <= 415 && point.y >= 16 && point.y <= 383) {
        Draw_Pixel(point.x, point.y, color);
    }
}

void Draw_StageLine(
    const int16_t left, const int16_t right, const int16_t y,
    const uint8_t color)
{
    if ((uint16_t)(y - 16) > 367) {
        return;
    }
    int16_t lower = Math16_Wrap(left - 32);
    int16_t upper = Math16_Wrap(right - 32);
    if (lower < 0 && upper < 0) {
        return;
    }
    if (lower > upper) {
        const int16_t saved = lower;
        lower = upper;
        upper = saved;
    }
    lower = MAX(0, lower);
    upper = MIN(383, upper);
    if (Math16_Wrap(upper - lower) < 0) {
        return;
    }
    for (int32_t x = lower; x <= upper; x++) {
        Draw_Pixel(x + 32, y, color);
    }
}

void Draw_CircleFill(
    const MATH16_VECTOR center, const uint16_t radius, const uint8_t color)
{
    if (radius == 0) {
        Draw_StagePoint(center, color);
        return;
    }
    uint16_t x = radius;
    uint16_t y = 0;
    int16_t error = Math16_Wrap(radius);
    do {
        Draw_StageLine(
            Math16_Wrap(center.x - x), Math16_Wrap(center.x + x),
            Math16_Wrap(center.y - y), color);
        Draw_StageLine(
            Math16_Wrap(center.x - x), Math16_Wrap(center.x + x),
            Math16_Wrap(center.y + y), color);
        error = Math16_Wrap(error - ((int32_t)y * 2 + 1));
        if (error < 0) {
            Draw_StageLine(
                Math16_Wrap(center.x - y), Math16_Wrap(center.x + y),
                Math16_Wrap(center.y - x), color);
            Draw_StageLine(
                Math16_Wrap(center.x - y), Math16_Wrap(center.x + y),
                Math16_Wrap(center.y + x), color);
            x = (uint16_t)(x - 1);
            error = Math16_Wrap(error + (int32_t)x * 2);
        }
        y = (uint16_t)(y + 1);
    } while (x >= y);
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

void Draw_SpritePlane(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t source_plane, const uint8_t color)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->layout != CDG_ALPHA && source_plane < 4);
    const uint16_t segment = (uint16_t)(0xa800u + (uint16_t)top * 5u);
    uint16_t destination = (uint16_t)((left / 16 - (left % 16 < 0 ? 1 : 0)) * 2
                                      + (bank->height - 1) * 80);
    const uint8_t shift = (uint16_t)left & 15;
    const uint16_t mask = shift < 8 //
        ? (uint16_t)(0xff00u | (255u >> shift))
        : (uint16_t)((255u >> (shift - 8)) << 8);
    const size_t words = ((size_t)bank->width + 15) / 16;
    uint32_t row = 0;
    do {
        uint16_t carry = 0;
        for (size_t word = 0; word <= words; word++) {
            uint16_t value = 0;
            if (word < words) {
                const uint16_t source =
                    M_CdgByte(bank, image, row, word * 2, source_plane)
                    | (uint16_t)M_CdgByte(
                          bank, image, row, word * 2 + 1, source_plane)
                        << 8;
                const uint16_t rotated = M_Rotate(source, shift);
                value = (rotated & mask) | carry;
                carry = rotated & (uint16_t)~mask;
            } else {
                value = carry;
            }
            for (size_t byte = 0; byte < 2; byte++) {
                const uint32_t address = (uint32_t)segment * 16
                    + (uint16_t)(destination + word * 2) + byte;
                uint8_t target;
                uint16_t offset;
                if (M_PlaneAddress(address, &target, &offset)) {
                    M_ColorByte(
                        offset, (uint8_t)(value >> (byte * 8)), 0, color);
                }
            }
        }
        destination = (uint16_t)(destination - 80);
        row++;
    } while ((destination & 0x8000) == 0);
}

void Draw_SpriteRollPlane(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t source_plane,
    const uint8_t destination_plane)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->layout != CDG_ALPHA);
    ASSERT(source_plane < 4 && destination_plane < 4);
    const uint16_t shifted =
        (uint16_t)((uint16_t)(top + bank->height - 1) << 6);
    uint16_t destination = (uint16_t)((left / 8 - (left % 8 < 0 ? 1 : 0))
                                      + shifted + (shifted >> 2));
    if (destination >= 32000) {
        destination = (uint16_t)(destination - 32000);
    }
    for (size_t row = 0; row < bank->height; row++) {
        for (size_t byte = 0; byte < ((size_t)bank->width + 7) / 8; byte++) {
            const uint8_t value =
                M_CdgByte(bank, image, row, byte, source_plane);
            const uint32_t address = m_PlaneBases[destination_plane]
                + (uint16_t)(destination + (byte & ~(size_t)3)) + (byte & 3);
            uint8_t target;
            uint16_t offset;
            if (M_PlaneAddress(address, &target, &offset)) {
                const uint8_t previous =
                    Video_ReadPlaneByte(g_Video->drawing_page, target, offset);
                Video_WritePlaneByte(target, offset, previous | value);
            }
        }
        destination = (uint16_t)(destination - 80);
        if ((destination & 0x8000) != 0) {
            destination = (uint16_t)(destination + 32000);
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

void Draw_TinyPattern(
    const BFNT *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const uint8_t extent)
{
    ASSERT(
        image < bank->count && bank->pixels != nullptr
        && bank->bits_per_pixel == 4);
    ASSERT(extent == 16 || extent == 32);
    const SUPER state = {
        .bank = bank,
        .image = image,
        .size = (size_t)bank->width * bank->height / 8 * 5,
    };
    M_TinyPattern(&state, left, top, extent);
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

void Draw_PackedZoomPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint16_t zoom)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(bank->width >= 8 && bank->width <= 2040 && bank->width % 8 == 0);
    ASSERT(bank->height > 0 && bank->height <= 255);
    const size_t plane_size = (size_t)bank->width * bank->height / 8;
    const SUPER state = {
        .bytes = bank->bytes + image * plane_size * 5,
        .size = plane_size * 5,
    };
    const uint16_t extent = (uint16_t)(zoom - 1);
    uint16_t source = (uint16_t)plane_size;
    int16_t y = top;
    for (uint16_t row = 0; row < bank->height; row++) {
        int16_t x = left;
        for (uint16_t byte = 0; byte < bank->width / 8; byte++) {
            uint8_t planes[4];
            for (size_t plane = 0; plane < 4; plane++) {
                planes[plane] = M_SourceByte(
                    &state, (uint16_t)(source + plane * plane_size));
            }
            source++;
            for (uint8_t bit = 0; bit < 8; bit++) {
                uint8_t color = 0;
                for (uint8_t plane = 0; plane < 4; plane++) {
                    if ((planes[plane] & (0x80u >> bit)) != 0) {
                        color |= (uint8_t)(1u << plane);
                    }
                }
                if (color != 0) {
                    Draw_StageBoxFill(
                        x, y, Math16_Wrap(x + extent), Math16_Wrap(y + extent),
                        color);
                }
                x = Math16_Wrap(x + zoom);
            }
        }
        y = Math16_Wrap(y + zoom);
    }
}

void Draw_PackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t plane,
    const uint8_t color, const bool roll)
{
    M_PackedMask(bank, image, left, top, plane, 15, color, roll);
}

void Draw_OrPackedPatternMask(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t source_plane,
    const uint8_t destination_mask, const bool roll)
{
    ASSERT(destination_mask < 16);
    M_PackedMask(
        bank, image, left, top, source_plane, destination_mask,
        destination_mask, roll);
}

RESULT Draw_PackedWave(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const int16_t length,
    int8_t amplitude, const uint16_t phase)
{
    ASSERT(image < bank->count && bank->bytes != nullptr);
    ASSERT(bank->width >= 16 && bank->width <= 2032 && bank->width % 16 == 0);
    ASSERT(bank->height > 0 && bank->height <= 96);
    FAIL_IF(length == 0, "Wave length division by zero");
    const uint16_t divisor = length < 0 ? (uint16_t)-(int32_t)length : length;
    const bool alternate = ((uint16_t)length >> 8) != 0;
    uint16_t origins[96];
    uint8_t shifts[96];
    for (uint16_t row = 0; row < bank->height; row++) {
        const uint8_t angle = (uint8_t)(row * 256u / divisor + phase);
        const int16_t product = amplitude * m_WaveSine[angle];
        const int16_t displacement =
            product >= 0 ? product / 128 : -((-product + 127) / 128);
        const int16_t x = Math16_Wrap(left + displacement);
        const int16_t aligned = Math16_Wrap((uint16_t)x & 0xfff0);
        origins[row] = (uint16_t)(((int32_t)top + row) * 80 + aligned / 8);
        shifts[row] = (uint16_t)x & 15;
        if (alternate) {
            amplitude = (int8_t)(uint8_t)-amplitude;
        }
    }
    const size_t size = (size_t)bank->width * bank->height / 8 * 5;
    SUPER state = {
        .bytes = bank->bytes + image * size,
        .size = size,
        .enabled = 15,
    };
    for (uint8_t plane = 0; plane < 5; plane++) {
        for (uint16_t row = 0; row < bank->height; row++) {
            state.destination = origins[row];
            const uint8_t shift = shifts[row];
            const uint16_t mask = m_WaveEdges[shift];
            uint16_t carry = 0;
            for (uint16_t word = 0; word < bank->width / 16; word++) {
                const uint16_t value = M_Rotate(M_Take(&state, 2), shift);
                M_Store(&state, 2, (uint16_t)(carry | (value & ~mask)), true);
                carry = value & mask;
            }
            M_Store(&state, 2, carry, false);
        }
        state.enabled = (uint8_t)(1u << plane);
        state.color = state.enabled;
    }
    return OK;
}

void Draw_Picture(
    const PI_IMAGE *const picture, const int16_t left, const int16_t top,
    const uint16_t mask)
{
    M_Picture(picture, 0, 0, picture->width, picture->height, left, top, mask);
}

void Draw_Quarter(
    const PI_IMAGE *const picture, const uint16_t quarter, const int16_t left,
    const int16_t top, const uint16_t mask)
{
    const uint16_t sx = quarter == 1 || quarter == 3 ? 320 : 0;
    const uint16_t sy = quarter == 2 || quarter == 3 ? 200 : 0;
    M_Picture(picture, sx, sy, 320, 200, left, top, mask);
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

void Draw_PointDigit(
    const int16_t left, const int16_t top, const uint8_t glyph,
    const uint8_t color)
{
    if (glyph < 12) {
        M_MaskGlyph(Patterns_GetPointDigit(glyph), 8, left, top, color);
    }
}

void Draw_Spark(
    const int16_t left, const int16_t top, const uint8_t cel,
    const uint8_t color)
{
    M_MaskGlyph(Patterns_GetSpark(cel & 7), 8, left, top, color);
}

void Draw_Pellet(
    const int16_t left, const int16_t top, const bool bottom,
    const uint8_t color)
{
    const uint8_t *const rows = Patterns_GetPelletRows(bottom);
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
    M_MaskGlyph(Patterns_GetPelletRows(false), 8, left, top, color);
}
