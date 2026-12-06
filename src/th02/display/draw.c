#include "th02/display/draw.h"

#include "th02/display/patterns.h"
#include "th02/display/text.h"
#include "th02/display/video.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

static GRCG m_Grcg;
const GRCG *const g_DrawGrcg = &m_Grcg;

void Draw_ChargerWriteByte(const uint16_t offset, const uint8_t mask)
{
    const uint16_t address = offset & 0x7fff;
    for (uint8_t plane = 0; plane < 4; plane++) {
        if (m_Grcg.mode == 0) {
            if (plane == 0) {
                Video_WritePlaneByte(plane, address, mask);
            }
        } else if ((m_Grcg.mode & (1u << plane)) == 0) {
            const uint8_t previous =
                Video_ReadPlaneByte(g_Video->drawing_page, plane, address);
            const uint8_t bits = (m_Grcg.mode & 0x40) != 0
                ? (previous & ~mask) | (m_Grcg.tiles[plane] & mask)
                : m_Grcg.tiles[plane];
            Video_WritePlaneByte(plane, address, bits);
        }
    }
}

static void M_ChargerWriteWord(const uint16_t offset, const uint16_t mask)
{
    Draw_ChargerWriteByte(offset, mask >> 8);
    Draw_ChargerWriteByte(offset + 1, mask & 255);
}

void Draw_ChargerInit(void)
{
    memset(&m_Grcg, 0, sizeof(m_Grcg));
}

void Draw_ChargerLoadTile(const uint8_t plane, const uint8_t byte)
{
    m_Grcg.tiles[plane] = byte;
}

static void M_ChargerSetTiles(const uint8_t tile)
{
    memset(m_Grcg.tiles, tile, sizeof(m_Grcg.tiles));
}

void Draw_ChargerSetColor(const uint8_t color)
{
    m_Grcg.mode = 0xc0;
    for (size_t plane = 0; plane < 4; plane++) {
        m_Grcg.tiles[plane] = (color & (1u << plane)) != 0 ? 255 : 0;
    }
}

void Draw_ChargerSetPlanes(const uint8_t planes)
{
    m_Grcg.mode = 0xc0 | (~planes & 15);
}

void Draw_ChargerDisable(void)
{
    m_Grcg.mode = 0;
}

static void M_Charge(const uint8_t color, const DRAW_BLEND blend)
{
    if (blend == DRAW_OR) {
        Draw_ChargerSetColor(15);
        Draw_ChargerSetPlanes(color);
    } else {
        Draw_ChargerSetColor(color);
    }
}

static CLIP m_Clip;
const CLIP *const g_DrawClip = &m_Clip;

static RESULT M_ClipAxis(
    const int16_t a, const int16_t b, const int16_t maximum, int16_t *const low,
    int16_t *const high)
{
    const int16_t first = a < b ? a : b;
    const int16_t last = a < b ? b : a;
    FAIL_IF(first > maximum || last < 0, "Clip axis is outside the screen");
    *low = first < 0 ? 0 : first;
    *high = last > maximum ? maximum : last;
    return OK;
}

static void M_ClipInit(CLIP *const clip)
{
    *clip = (CLIP) { .right = VIDEO_WIDTH - 1, .bottom = VIDEO_HEIGHT - 1 };
}

void Draw_ClipReset(void)
{
    M_ClipInit(&m_Clip);
}

void Draw_ClipSetPlayfield(void)
{
    memset(&m_Clip, 0, sizeof(m_Clip));
    m_Clip.left = 32;
    m_Clip.right = 416;
    m_Clip.bottom = 399;
}

static RESULT M_ClipSet(
    CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom)
{
    MUST(M_ClipAxis(left, right, VIDEO_WIDTH - 1, &clip->left, &clip->right));
    MUST(M_ClipAxis(top, bottom, VIDEO_HEIGHT - 1, &clip->top, &clip->bottom));
    return OK;
}

void Draw_ClipSetSidePanel(void)
{
    Result_Ignore(M_ClipSet(&m_Clip, 416, 0, 639, 399));
}

void Draw_ClipSetSummonArea(void)
{
    Result_Ignore(M_ClipSet(&m_Clip, 32, 16, 416, 320));
}

void Draw_ClipSetScoreTable(void)
{
    Result_Ignore(M_ClipSet(&m_Clip, 128, 96, 512, 304));
}

enum { M_LEFT = 1, M_RIGHT = 2, M_BOTTOM = 4, M_TOP = 8 };

static int32_t M_Signed16(const int32_t value)
{
    const uint16_t bits = (uint16_t)value;
    return bits < 0x8000 ? bits : (int32_t)bits - 65536;
}

static void M_Check(const CLIP *const clip)
{
    ASSERT(
        clip->left >= 0 && clip->left <= clip->right
        && clip->right < VIDEO_WIDTH);
    ASSERT(
        clip->top >= 0 && clip->top <= clip->bottom
        && clip->bottom < VIDEO_HEIGHT);
    ASSERT(
        g_DrawGrcg->mode == 0 || (g_DrawGrcg->mode & 0xf0) == 0x80
        || (g_DrawGrcg->mode & 0xf0) == 0xc0);
}

static bool M_Axis(
    const int16_t a, const int16_t b, const int16_t low, const int16_t high,
    int32_t *const first, int32_t *const last)
{
    int32_t end = M_Signed16((a < b ? b : a) - low);
    if (end < 0) {
        return false;
    }
    int32_t start = M_Signed16((a < b ? a : b) - low);
    start = start < 0 ? 0 : start;
    end = end > high - low ? high - low : end;
    if (start > end) {
        return false;
    }
    *first = low + start;
    *last = low + end;
    return true;
}

static uint8_t M_OutCode(
    const CLIP *const clip, const int32_t x, const int32_t y)
{
    uint8_t code = 0;
    if (x < clip->left) {
        code |= M_LEFT;
    } else if (x > clip->right) {
        code |= M_RIGHT;
    }
    if (y < 0) {
        code |= M_TOP;
    } else if (y > clip->bottom - clip->top) {
        code |= M_BOTTOM;
    }
    return code;
}

static int32_t M_Intersect(
    const int32_t offset, const int32_t difference, const int32_t length)
{
    ASSERT(length != 0);
    const int32_t quotient = offset * difference / length;
    ASSERT(quotient >= INT16_MIN && quotient <= INT16_MAX);
    return quotient;
}

static void M_CutLine(
    const CLIP *const clip, int32_t *const x, int32_t *const y,
    uint8_t *const code, const int32_t end_x, const int32_t end_y)
{
    if (*code == 0) {
        return;
    }
    const int32_t height = clip->bottom - clip->top;
    int32_t edge;
    if ((*code & (M_LEFT | M_RIGHT)) != 0) {
        edge = (*code & M_LEFT) != 0 ? clip->left : clip->right;
        const int32_t dx = M_Signed16(*x - end_x);
        if (dx == 0) {
            return;
        }
        const int32_t dy = M_Signed16(*y - end_y);
        const int32_t offset = M_Signed16(edge - end_x);
        *y = M_Signed16(end_y + M_Intersect(offset, dy, dx));
        *x = edge;
        if (*y >= 0 && *y <= height) {
            *code = 0;
            return;
        }
        edge = *y < 0 ? 0 : height;
    } else {
        edge = (*code & M_BOTTOM) != 0 ? height : 0;
    }
    const int32_t dy = M_Signed16(*y - end_y);
    if (dy == 0) {
        return;
    }
    const int32_t dx = M_Signed16(*x - end_x);
    const int32_t offset = M_Signed16(edge - end_y);
    *x = M_Signed16(end_x + M_Intersect(offset, dx, dy));
    *y = edge;
    *code = M_OutCode(clip, *x, *y);
}

static void M_BoxFill(
    const CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom)
{
    M_Check(clip);
    int32_t x1;
    int32_t x2;
    int32_t y1;
    int32_t y2;
    if (!M_Axis(left, right, clip->left, clip->right, &x1, &x2)
        || !M_Axis(top, bottom, clip->top, clip->bottom, &y1, &y2)) {
        return;
    }
    for (int32_t y = y2; y >= y1; y--) {
        for (int32_t byte = x1 / 16 * 2; byte <= x2 / 16 * 2 + 1; byte++) {
            uint8_t mask = 0;
            for (int32_t bit = 0; bit < 8; bit++) {
                if (byte * 8 + bit >= x1 && byte * 8 + bit <= x2) {
                    mask |= 0x80u >> bit;
                }
            }
            const uint16_t offset = y * 80 + byte;
            Draw_ChargerWriteByte(offset, mask);
        }
    }
}

void Draw_BoxFill(
    const CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom, const uint8_t color)
{
    M_Charge(color, DRAW_REPLACE);
    M_BoxFill(clip, left, top, right, bottom);
}

static void M_HLine(
    const CLIP *const clip, const int16_t left, const int16_t right,
    const int16_t y)
{
    M_Check(clip);
    if ((uint16_t)((uint16_t)y - (uint16_t)clip->top)
        > clip->bottom - clip->top) {
        return;
    }
    int32_t first = M_Signed16(left - clip->left);
    int32_t last = M_Signed16(right - clip->left);
    if (first < 0 && last < 0) {
        return;
    }
    if (first > last) {
        const int32_t swap = first;
        first = last;
        last = swap;
    }
    first = first < 0 ? 0 : first;
    last = last > clip->right - clip->left ? clip->right - clip->left : last;
    if (first <= last) {
        M_BoxFill(clip, clip->left + first, y, clip->left + last, y);
    }
}

void Draw_VLine(
    const CLIP *const clip, const int16_t x, const int16_t top,
    const int16_t bottom, const uint8_t color)
{
    M_Charge(color, DRAW_REPLACE);
    M_Check(clip);
    int32_t first;
    int32_t last;
    if (x < clip->left || x > clip->right
        || !M_Axis(top, bottom, clip->top, clip->bottom, &first, &last)) {
        return;
    }
    const uint8_t mask = 0x80u >> (x & 7);
    for (int32_t y = first; y <= last; y++) {
        Draw_ChargerWriteByte(y * 80 + x / 8, mask);
    }
}

void Draw_Line(
    const CLIP *const clip, const MATH16_VECTOR from, const MATH16_VECTOR to,
    const uint8_t color)
{
    M_Charge(color, DRAW_REPLACE);
    M_Check(clip);
    int32_t x1 = from.x;
    int32_t x2 = to.x;
    int32_t y1 = M_Signed16(from.y - clip->top);
    int32_t y2 = M_Signed16(to.y - clip->top);
    uint8_t first = M_OutCode(clip, x1, y1);
    uint8_t last = M_OutCode(clip, x2, y2);
    if ((first & last) != 0) {
        return;
    }
    M_CutLine(clip, &x1, &y1, &first, x2, y2);
    if ((first | last) != 0) {
        M_CutLine(clip, &x2, &y2, &last, x1, y1);
        if ((first | last) != 0) {
            return;
        }
    }
    if (x1 > x2) {
        const int32_t x = x1;
        const int32_t y = y1;
        x1 = x2;
        y1 = y2;
        x2 = x;
        y2 = y;
    }
    y1 += clip->top;
    y2 += clip->top;
    const int32_t dx = x2 - x1;
    const int32_t step_y = y2 < y1 ? -1 : 1;
    const int32_t dy = (y2 - y1) * step_y;
    uint32_t error = 0x8000;
    if (dx <= dy) {
        const uint32_t step = dx == dy ? 65536u : (uint32_t)dx * 65536u / dy;
        for (int32_t i = 0; i <= dy; i++) {
            Draw_ChargerWriteByte(y1 * 80 + x1 / 8, 0x80u >> (x1 & 7));
            error += step;
            x1 += error >> 16;
            error &= 65535;
            y1 += step_y;
        }
    } else {
        const uint32_t step = (uint32_t)dy * 65536u / dx;
        uint16_t address = y1 * 80 + x1 / 16 * 2;
        uint16_t mask = 0;
        for (int32_t x = x1; x <= x2; x++) {
            const uint16_t next = y1 * 80 + x / 16 * 2;
            if (next != address) {
                M_ChargerWriteWord(address, mask);
                address = next;
                mask = 0;
            }
            mask |= 0x8000u >> (x & 15);
            error += step;
            if (error > UINT16_MAX) {
                y1 += step_y;
                error &= 65535;
            }
        }
        M_ChargerWriteWord(address, mask);
    }
}

void Draw_RoundBoxFill(
    const CLIP *const clip, const int16_t left, const int16_t top,
    const int16_t right, const int16_t bottom, const uint16_t radius,
    const uint8_t color)
{
    M_Charge(color, DRAW_REPLACE);
    M_Check(clip);
    int32_t x1 = left < right ? left : right;
    int32_t x2 = left < right ? right : left;
    int32_t y1 = top < bottom ? top : bottom;
    int32_t y2 = top < bottom ? bottom : top;
    const int32_t horizontal = (x2 - x1) / 2;
    const int32_t vertical = (y2 - y1) / 2;
    int32_t r = radius < horizontal ? radius : horizontal;
    r = r < vertical ? r : vertical;
    if (r == 0) {
        M_BoxFill(clip, left, top, right, bottom);
        return;
    }
    y1 += r;
    y2 -= r;
    if (y2 - 1 >= y1 + 1) {
        M_BoxFill(clip, x1, y1 + 1, x2, y2 - 1);
    }
    x1 += r;
    x2 -= r;
    int32_t wx = r;
    int32_t wy = 0;
    int32_t error = r;
    do {
        M_HLine(clip, x1 - wx, x2 + wx, y1 - wy);
        M_HLine(clip, x1 - wx, x2 + wx, y2 + wy);
        error = M_Signed16(error - (wy * 2 + 1));
        if (error < 0) {
            M_HLine(clip, x1 - wy, x2 + wy, y1 - wx);
            M_HLine(clip, x1 - wy, x2 + wy, y2 + wx);
            wx--;
            error = M_Signed16(error + wx * 2);
        }
        wy++;
    } while (wx >= wy);
}

typedef struct {
    int16_t x;
    int16_t step;
    uint16_t fraction;
    uint16_t error;
} EDGE;

static int16_t M_Divide(const int32_t numerator, const int16_t denominator)
{
    ASSERT(denominator != 0);
    const int32_t quotient = numerator / denominator;
    ASSERT(quotient >= INT16_MIN && quotient <= INT16_MAX);
    return (int16_t)quotient;
}

static EDGE M_Edge(const int16_t from, const int16_t to, int16_t height)
{
    if (height == 0) {
        height = 1;
    }
    const int16_t difference = Math16_Wrap(to - from);
    const int16_t quotient = M_Divide(difference, height);
    const int32_t remainder = difference % height;
    const uint32_t magnitude = remainder < 0 ? -remainder : remainder;
    const uint32_t fraction = magnitude * 65536u / (uint16_t)height;
    ASSERT(fraction <= UINT16_MAX);
    return (EDGE) {
        .x = from,
        .step = Math16_Wrap(quotient - (remainder < 0)),
        .fraction = (uint16_t)(remainder < 0 ? 0u - fraction : fraction),
        .error = 0x8000,
    };
}

static void M_Advance(EDGE *const edge)
{
    const uint32_t sum = (uint32_t)edge->error + edge->fraction;
    edge->error = (uint16_t)sum;
    edge->x = Math16_Wrap(edge->x + edge->step + (sum > UINT16_MAX));
}

static void M_Span(
    const CLIP *const clip, const uint16_t row, const int16_t a,
    const int16_t b)
{
    if (row > (clip->bottom - clip->top) * 80) {
        return;
    }
    int16_t left = Math16_Wrap(a - clip->left);
    int16_t right = Math16_Wrap(b - clip->left);
    if (left < 0 && right < 0) {
        return;
    }
    if (left > right) {
        const int16_t swap = left;
        left = right;
        right = swap;
    }
    left = left < 0 ? 0 : left;
    const int16_t width = clip->right - clip->left;
    right = right > width ? width : right;
    if (right < left) {
        return;
    }
    left += clip->left;
    right += clip->left;
    for (int32_t byte = left / 16 * 2; byte <= right / 16 * 2 + 1; byte++) {
        uint8_t mask = 0;
        for (int32_t bit = 0; bit < 8; bit++) {
            if (byte * 8 + bit >= left && byte * 8 + bit <= right) {
                mask |= 0x80u >> bit;
            }
        }
        const uint16_t address = (uint16_t)(clip->top * 80 + row + byte);
        for (uint8_t plane = 0; plane < 4; plane++) {
            if (g_DrawGrcg->mode == 0) {
                if (plane == 0) {
                    Video_WritePlaneByte(plane, address, mask);
                }
            } else if ((g_DrawGrcg->mode & (1u << plane)) == 0) {
                const uint8_t old =
                    Video_ReadPlaneByte(g_Video->drawing_page, plane, address);
                const uint8_t value =
                    (old & ~mask) | (g_DrawGrcg->tiles[plane] & mask);
                Video_WritePlaneByte(plane, address, value);
            }
        }
    }
}

static void M_Trapezoid(
    const CLIP *const clip, EDGE *const a, EDGE *const b, const int16_t top,
    int16_t rows)
{
    uint16_t row = (uint16_t)((uint16_t)(top - clip->top) * 80u);
    do {
        M_Span(clip, row, a->x, b->x);
        M_Advance(a);
        M_Advance(b);
        row = (uint16_t)(row + 80u);
        rows = Math16_Wrap(rows - 1);
    } while (rows >= 0);
}

static int32_t M_Next(
    const int32_t index, const int32_t count, const int32_t step)
{
    const int32_t next = index + step;
    return next < 0 ? count - 1 : next == count ? 0 : next;
}

static EDGE M_ClipEdge(
    const MATH16_VECTOR from, const MATH16_VECTOR to, const int16_t top)
{
    int16_t x = from.x;
    if (from.y < top) {
        const int16_t delta_x = Math16_Wrap(from.x - to.x);
        const int16_t delta_y = Math16_Wrap(top - from.y);
        const int16_t height = Math16_Wrap(from.y - to.y);
        x = Math16_Wrap(
            (int32_t)x + M_Divide((int32_t)delta_x * delta_y, height));
    }
    return M_Edge(x, to.x, Math16_Wrap(to.y - top));
}

void Draw_Polygon(
    const CLIP *const clip, const MATH16_VECTOR *const points,
    const uint8_t count, const uint8_t color, const DRAW_BLEND blend)
{
    ASSERT(count >= 2);
    M_Charge(color, blend);
    ASSERT(clip->left >= 0 && clip->left <= clip->right && clip->right < 640);
    ASSERT(clip->top >= 0 && clip->top <= clip->bottom && clip->bottom < 400);
    ASSERT(g_DrawGrcg->mode == 0 || (g_DrawGrcg->mode & 0xf0) == 0xc0);
    int32_t left = 0;
    int32_t right = 0;
    int16_t top = points[0].y;
    int16_t bottom = top;
    int16_t min_x = points[0].x;
    int16_t max_x = min_x;
    for (int32_t i = 1; i < count; i++) {
        const MATH16_VECTOR point = points[i];
        if (point.y < top) {
            top = point.y;
            left = right = i;
        } else if (point.y == top) {
            right = i;
        } else if (point.y > bottom) {
            bottom = point.y;
        }
        min_x = point.x < min_x ? point.x : min_x;
        max_x = point.x > max_x ? point.x : max_x;
    }
    if (min_x > clip->right || max_x < clip->left || top > clip->bottom
        || bottom < clip->top) {
        return;
    }
    bottom = bottom > clip->bottom ? clip->bottom : bottom;
    if (left == 0 && right == count - 1) {
        left = count - 1;
        right = 0;
    }
    int32_t previous_left;
    int32_t previous_right;
    int32_t steps = 0;
    do {
        ASSERT(steps < count);
        steps++;
        previous_left = left;
        left = M_Next(left, count, -1);
    } while (points[left].y < clip->top);
    steps = 0;
    do {
        ASSERT(steps < count);
        steps++;
        previous_right = right;
        right = M_Next(right, count, 1);
    } while (points[right].y < clip->top);
    top = points[previous_left].y < clip->top //
        ? clip->top
        : points[previous_left].y;
    EDGE a = M_ClipEdge(points[previous_left], points[left], top);
    EDGE b = M_ClipEdge(points[previous_right], points[right], top);
    for (int32_t segment = 0;; segment++) {
        ASSERT(segment <= count * 2);
        const int16_t end =
            points[left].y < points[right].y ? points[left].y : points[right].y;
        if (bottom <= end) {
            M_Trapezoid(clip, &a, &b, top, Math16_Wrap(bottom - top));
            return;
        }
        M_Trapezoid(clip, &a, &b, top, Math16_Wrap(end - 1 - top));
        top = end;
        if (top == points[left].y) {
            previous_left = left;
            left = M_Next(left, count, -1);
            a = M_Edge(
                points[previous_left].x, points[left].x,
                Math16_Wrap(points[left].y - top));
        }
        if (top == points[right].y) {
            previous_right = right;
            right = M_Next(right, count, 1);
            b = M_Edge(
                points[previous_right].x, points[right].x,
                Math16_Wrap(points[right].y - top));
        }
    }
}

static void M_DotByte(const uint32_t address, const uint8_t mask)
{
    const uint16_t offset = address % VIDEO_PLANE_SIZE;
    if (g_DrawGrcg->mode == 0) {
        Video_WritePlaneByte(address / VIDEO_PLANE_SIZE, offset, mask);
        return;
    }
    for (uint8_t plane = 0; plane < 4; plane++) {
        if ((g_DrawGrcg->mode & (1u << plane)) != 0) {
            continue;
        }
        uint8_t bits = g_DrawGrcg->tiles[plane];
        if ((g_DrawGrcg->mode & 0x40) != 0) {
            const uint8_t previous =
                Video_ReadPlaneByte(g_Video->drawing_page, plane, offset);
            bits = (previous & ~mask) | (bits & mask);
        }
        Video_WritePlaneByte(plane, offset, bits);
    }
}

static void M_CirclePoint(
    const CLIP *const clip, const int x, const int relative_y)
{
    const uint32_t offset = (relative_y + clip->top) * 80 + x / 8;
    M_DotByte(offset, 0x80u >> (x & 7));
}

static bool M_CirclePair(
    const CLIP *const clip, const int16_t x, const int dx, const int relative_y)
{
    const int16_t left = Math16_Wrap(x - dx);
    if (dx != 0 && left >= clip->left) {
        if (left > clip->right) {
            return false;
        }
        M_CirclePoint(clip, left, relative_y);
    }
    const int16_t right = Math16_Wrap(x + dx);
    if (right >= clip->left && right <= clip->right) {
        M_CirclePoint(clip, right, relative_y);
    }
    return true;
}

static void M_CirclePart(
    const CLIP *const clip, const int16_t x, const int16_t relative_y,
    const int dx, const int dy, const bool clipped)
{
    const int height = clip->bottom - clip->top;
    if (dy != 0) {
        const int16_t top = Math16_Wrap(relative_y - dy);
        if (top > height) {
            return;
        }
        if (top >= 0 && !M_CirclePair(clip, x, dx, top)) {
            return;
        }
    }
    const int16_t bottom = Math16_Wrap(relative_y + dy);
    if (bottom >= 0 && bottom <= height - clipped) {
        M_CirclePair(clip, x, dx, bottom);
    }
}

void Draw_Dot(
    const int16_t left, const int16_t top, const uint8_t size,
    const uint8_t color)
{
    ASSERT(size <= 5);
    M_Charge(color, DRAW_REPLACE);
    const uint8_t mode = g_DrawGrcg->mode;
    ASSERT(mode == 0 || (mode & 0xf0) == 0xc0);
    const uint16_t pattern = (uint8_t)(0xffu << (8 - size));
    const unsigned shift = (uint16_t)left & 7;
    const uint16_t mask =
        (uint16_t)((pattern >> shift) | (pattern << (16 - shift)));
    const uint16_t scaled = (uint16_t)((uint16_t)top << 6);
    uint16_t offset =
        (uint16_t)(left / 8 - (left % 8 < 0) + scaled + (scaled >> 2));
    for (unsigned row = 0; row < size; row++) {
        M_DotByte(offset, (uint8_t)mask);
        M_DotByte((uint32_t)offset + 1, (uint8_t)(mask >> 8));
        offset = (uint16_t)(offset + 80);
    }
}

void Draw_Circle(
    const CLIP *const clip, const MATH16_VECTOR center, const uint16_t radius,
    const uint8_t color)
{
    ASSERT(radius <= 1020);
    M_Charge(color, DRAW_REPLACE);
    if (radius == 0) {
        return;
    }
    const int16_t x = center.x;
    const int16_t y = center.y;
    const int height = clip->bottom - clip->top;
    const int16_t relative_y = Math16_Wrap(y - clip->top);
    const int16_t top = Math16_Wrap(relative_y - radius);
    const int16_t bottom = Math16_Wrap(relative_y + radius);
    const int16_t left = Math16_Wrap(x - radius);
    const int16_t right = Math16_Wrap(x + radius);
    if (top > height || bottom < 0 || left > clip->right
        || right < clip->left) {
        return;
    }
    const bool clipped = top < 0 || bottom > height
        || Math16_Wrap(left - clip->left) < 0 || right > clip->right;
    int dx = radius;
    int dy = 0;
    int error = radius;
    do {
        M_CirclePart(clip, x, relative_y, dx, dy, clipped);
        if (dx != dy) {
            M_CirclePart(clip, x, relative_y, dy, dx, clipped);
        }
        error -= dy * 2 + 1;
        if (error < 0) {
            dx--;
            error += dx * 2;
        }
        dy++;
    } while (dx >= dy);
}

void Draw_CircleFill(
    const CLIP *const clip, const MATH16_VECTOR center, const uint16_t radius,
    const uint8_t color)
{
    ASSERT(radius <= 1020);
    M_Charge(color, DRAW_REPLACE);
    const int16_t x = center.x;
    const int16_t y = center.y;
    if (radius == 0) {
        if (x >= clip->left && x <= clip->right && y >= clip->top
            && y <= clip->bottom) {
            M_CirclePoint(clip, x, y - clip->top);
        }
        return;
    }
    int dx = radius;
    int dy = 0;
    int error = radius;
    do {
        M_HLine(
            clip, Math16_Wrap(x - dx), Math16_Wrap(x + dx),
            Math16_Wrap(y - dy));
        M_HLine(
            clip, Math16_Wrap(x - dx), Math16_Wrap(x + dx),
            Math16_Wrap(y + dy));
        error -= dy * 2 + 1;
        if (error < 0) {
            M_HLine(
                clip, Math16_Wrap(x - dy), Math16_Wrap(x + dy),
                Math16_Wrap(y - dx));
            M_HLine(
                clip, Math16_Wrap(x - dy), Math16_Wrap(x + dy),
                Math16_Wrap(y + dx));
            dx--;
            error += dx * 2;
        }
        dy++;
    } while (dx >= dy);
}

static int32_t M_BlitSigned16(const int32_t value)
{
    const uint16_t bits = (uint16_t)value;
    return bits < 0x8000 ? bits : (int32_t)bits - 65536;
}

static void M_BlitDrawPlane(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const uint8_t source_plane, const uint16_t mode, const bool roll)
{
    const size_t width = pattern->size >> 8;
    const size_t height = pattern->size & 255;
    const size_t plane_size = width * height;
    ASSERT(width >= 1 && width <= 8 && height != 0);
    ASSERT(source_plane < 5 && (mode & 0xf0) == 0xc0);
    ASSERT(pattern->data != nullptr && pattern->storage_size >= plane_size * 5);
    const uint8_t selected = (uint8_t)~mode & 15;
    const uint8_t tile = mode >> 8;
    const size_t shift = (uint16_t)left & 7;
    for (size_t y = 0; y < height; y++) {
        int32_t row = top + (int32_t)y;
        if (roll && row >= VIDEO_HEIGHT) {
            row -= VIDEO_HEIGHT;
        }
        const uint16_t start =
            (uint16_t)((uint16_t)row * 80u + ((uint16_t)left >> 3));
        for (size_t x = 0; x < width * 8; x++) {
            const uint8_t bits =
                pattern->data[source_plane * plane_size + y * width + x / 8];
            if ((bits & (0x80u >> (x % 8))) != 0) {
                const size_t bit = (x + shift) % 8;
                const size_t pixel =
                    ((start + (x + shift) / 8) % VIDEO_PLANE_SIZE) * 8 + bit;
                Video_WritePixel(
                    pixel, (uint8_t)~selected,
                    (tile & (0x80u >> bit)) != 0 ? selected : 0);
            }
        }
    }
}

static void M_BlitDraw(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const bool roll)
{
    const size_t byte_width = pattern->size >> 8;
    const size_t height = pattern->size & 255;
    const size_t plane_size = byte_width * height;
    ASSERT(byte_width >= 1 && byte_width <= 8 && height != 0);
    ASSERT(pattern->data != nullptr && pattern->storage_size >= plane_size * 5);
    const uint16_t column = (uint16_t)left >> 3;
    const size_t shift = (uint16_t)left & 7;
    for (size_t y = 0; y < height; y++) {
        int32_t row = top + (int32_t)y;
        if (roll && row >= VIDEO_HEIGHT) {
            row -= VIDEO_HEIGHT;
        }
        const uint16_t row_offset = (uint16_t)((uint16_t)row * 80u + column);
        for (size_t x = 0; x < byte_width * 8; x++) {
            const size_t source = y * byte_width + x / 8;
            const uint8_t bit = 0x80u >> (x % 8);
            uint8_t color = 0;
            for (size_t plane = 0; plane < 4; plane++) {
                if ((pattern->data[(plane + 1) * plane_size + source] & bit)
                    != 0) {
                    color |= 1u << plane;
                }
            }
            const size_t offset =
                ((row_offset + (x + shift) / 8) % VIDEO_PLANE_SIZE) * 8
                + (x + shift) % 8;
            const bool covered = (pattern->data[source] & bit) != 0;
            Video_WritePixel(offset, covered ? 0 : 255, color);
        }
    }
}

static void M_BlitPut(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    M_BlitDraw(pattern, left, top, false);
}

static void M_BlitRollPut(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    ASSERT(top < VIDEO_HEIGHT);
    M_BlitDraw(pattern, left, top, true);
}

static bool M_BlitPutRect(
    const PATTERN *const pattern, const CLIP *const clip, const int16_t left,
    const int16_t top)
{
    const int32_t byte_width = pattern->size >> 8;
    const int32_t height = pattern->size & 255;
    const size_t plane_size = (size_t)byte_width * height;
    ASSERT(byte_width >= 1 && byte_width <= 8 && height != 0);
    ASSERT(pattern->data != nullptr && pattern->storage_size >= plane_size * 5);
    ASSERT(
        clip->left >= 0 && clip->left <= clip->right
        && clip->right < VIDEO_WIDTH);
    ASSERT(
        clip->top >= 0 && clip->top <= clip->bottom
        && clip->bottom < VIDEO_HEIGHT);
    if (M_BlitSigned16(left + byte_width * 8 - 1) <= clip->right
        && left >= clip->left && top >= clip->top
        && M_BlitSigned16(top + height) < clip->bottom) {
        M_BlitPut(pattern, left, top);
        return true;
    }
    bool drew = false;
    for (int32_t y = 0; y < height; y++) {
        const int32_t screen_y = top + y;
        if (screen_y < clip->top || screen_y > clip->bottom) {
            continue;
        }
        for (int32_t x = 0; x < byte_width * 8; x++) {
            const int32_t screen_x = left + x;
            if (screen_x < clip->left || screen_x > clip->right) {
                continue;
            }
            const size_t source = (size_t)y * byte_width + x / 8;
            drew = true;
            const uint8_t bit = 0x80u >> (x % 8);
            uint8_t color = 0;
            for (size_t plane = 0; plane < 4; plane++) {
                if ((pattern->data[(plane + 1) * plane_size + source] & bit)
                    != 0) {
                    color |= 1u << plane;
                }
            }
            const size_t offset = (size_t)screen_y * VIDEO_WIDTH + screen_x;
            const bool covered = (pattern->data[source] & bit) != 0;
            Video_WritePixel(offset, covered ? 0 : 255, color);
        }
    }
    return drew;
}

static void M_BlitRollPutTiny(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    ASSERT(top >= 0 && top < VIDEO_HEIGHT);
    ASSERT(pattern->size == 0x0210 && pattern->data != nullptr);
    ASSERT(pattern->storage_size >= 2);
    size_t offset = 0;
    size_t records = 0;
    while (pattern->data[offset] == 0x80) {
        ASSERT(records < 4 && offset + 34 <= pattern->storage_size);
        const uint8_t color = pattern->data[offset + 1] & 15;
        uint16_t row_offset = (uint16_t)(top * 80u + ((uint16_t)left >> 3));
        bool roll = row_offset >= (VIDEO_HEIGHT - 16 + 1) * 80;
        const size_t shift = (uint16_t)left & 7;
        for (size_t y = 0; y < 16; y++) {
            for (size_t x = 0; x < 16; x++) {
                const uint8_t mask = pattern->data[offset + 2 + y * 2 + x / 8];
                if ((mask & (0x80u >> (x % 8))) != 0) {
                    const size_t pixel =
                        ((row_offset + (x + shift) / 8) % VIDEO_PLANE_SIZE) * 8
                        + (x + shift) % 8;
                    Video_WritePixel(pixel, 0, color);
                }
            }
            row_offset += 80;
            if (roll && row_offset >= VIDEO_HEIGHT * 80) {
                row_offset -= VIDEO_HEIGHT * 80;
                roll = false;
            }
        }
        offset += 34;
        records++;
        ASSERT(offset + 2 <= pattern->storage_size);
    }
}

static void M_BlitPutPlane(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const uint8_t source_plane, const uint16_t mode)
{
    M_BlitDrawPlane(pattern, left, top, source_plane, mode, false);
}

static void M_BlitRollPutPlane(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const uint8_t source_plane, const uint16_t mode)
{
    ASSERT(top >= 0 && top < VIDEO_HEIGHT);
    M_BlitDrawPlane(pattern, left, top, source_plane, mode, true);
}

static void M_BlitZoom(
    const PATTERN *const pattern, const CLIP *const clip, const int16_t left,
    const int16_t top, const int16_t scale)
{
    const size_t width = pattern->size >> 8;
    const size_t height = pattern->size & 255;
    const size_t plane_size = width * height;
    ASSERT(width >= 1 && width <= 8 && height != 0);
    ASSERT(pattern->data != nullptr && pattern->storage_size >= plane_size * 5);
    const int32_t end = M_BlitSigned16((int32_t)scale - 1);
    int16_t draw_y = top;
    for (size_t y = 0; y < height; y++) {
        int16_t draw_x = left;
        for (size_t x = 0; x < width * 8; x++) {
            const size_t source = y * width + x / 8;
            const uint8_t bit = 0x80u >> (x % 8);
            uint8_t color = 0;
            for (size_t plane = 0; plane < 4; plane++) {
                if ((pattern->data[(plane + 1) * plane_size + source] & bit)
                    != 0) {
                    color |= 1u << plane;
                }
            }
            if (color != 0) {
                const int16_t right = M_BlitSigned16(draw_x + end);
                const int16_t bottom = M_BlitSigned16(draw_y + end);
                Draw_BoxFill(clip, draw_x, draw_y, right, bottom, color);
            }
            draw_x = M_BlitSigned16(draw_x + scale);
        }
        draw_y = M_BlitSigned16(draw_y + scale);
    }
    Draw_ChargerDisable();
}

static void M_BlitOverPut8(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    const size_t width = pattern->size >> 8;
    const size_t height = pattern->size & 255;
    const size_t plane_size = width * height;
    ASSERT(width >= 1 && width <= 8 && height != 0);
    ASSERT(pattern->data != nullptr && pattern->storage_size >= plane_size * 5);
    for (uint8_t plane = 0; plane < 4; plane++) {
        for (size_t y = 0; y < height; y++) {
            const uint16_t row =
                (uint16_t)(((uint16_t)top + y) * 80u + ((uint16_t)left >> 3));
            for (size_t byte = 0; byte < width; byte++) {
                uint16_t offset = (uint16_t)(row + byte);
                uint8_t destination = plane;
                if (offset >= VIDEO_PLANE_SIZE) {
                    if (plane >= 2) {
                        continue;
                    }
                    offset -= VIDEO_PLANE_SIZE;
                    destination++;
                }
                Video_WritePlaneByte(
                    destination, offset,
                    pattern->data[(plane + 1) * plane_size + y * width + byte]);
            }
        }
    }
}

static void M_Tiles(const uint8_t tile)
{
    Draw_ChargerDisable();
    M_ChargerSetTiles(tile);
}

void Draw_Sprite(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    M_BlitPut(pattern, left, top);
    M_Tiles(255);
}

void Draw_SpriteRoll(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    M_BlitRollPut(pattern, left, top);
    M_Tiles(255);
}

void Draw_SpriteRect(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    if (M_BlitPutRect(pattern, g_DrawClip, left, top)) {
        M_Tiles(255);
    }
}

void Draw_SpriteRollTiny(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    M_BlitRollPutTiny(pattern, left, top);
    size_t offset = 0;
    while (pattern->data[offset] == 0x80) {
        Draw_ChargerSetColor(pattern->data[offset + 1]);
        Draw_ChargerDisable();
        offset += 34;
    }
}

void Draw_SpritePlane(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const uint8_t source_plane, const uint16_t mode)
{
    M_BlitPutPlane(pattern, left, top, source_plane, mode);
    M_Tiles(mode >> 8);
}

void Draw_SpriteRollPlane(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const uint8_t source_plane, const uint16_t mode)
{
    M_BlitRollPutPlane(pattern, left, top, source_plane, mode);
    M_Tiles(mode >> 8);
}

void Draw_SpriteZoom(
    const PATTERN *const pattern, const int16_t left, const int16_t top,
    const int16_t scale)
{
    M_BlitZoom(pattern, g_DrawClip, left, top, scale);
}

void Draw_SpriteOpaque(
    const PATTERN *const pattern, const int16_t left, const int16_t top)
{
    ASSERT(g_DrawGrcg->mode == 0);
    M_BlitOverPut8(pattern, left, top);
}

void Draw_MaskByte(
    const uint32_t offset, const uint8_t mask, const uint8_t color)
{
    for (uint32_t bit = 0; bit < 8; bit++) {
        if ((mask & (0x80u >> bit)) != 0) {
            Video_WritePixel((offset & 0x7fff) * 8 + bit, 0, color & 15);
        }
    }
}

static void M_Gaiji(
    const uint16_t *const rows, const uint16_t offset, const uint16_t shift,
    const uint8_t color)
{
    for (size_t y = 0; y < 16; y++) {
        const uint16_t start = (uint16_t)(offset + y * 80);
        for (size_t x = 0; x < 16; x++) {
            if ((rows[y] & (0x8000u >> x)) != 0) {
                const size_t pixel =
                    ((start + (x + shift) / 8) % VIDEO_PLANE_SIZE) * 8
                    + (x + shift) % 8;
                Video_WritePixel(pixel, 0, color & 15);
            }
        }
    }
}

void Draw_Gaiji(
    const GAIJI *const bank, const int16_t left, const int16_t top,
    const uint8_t glyph, const uint8_t color, const bool carry)
{
    const uint16_t selected = glyph + (carry ? 1 : 0);
    const uint16_t offset =
        (uint16_t)((uint16_t)top * 80u + ((uint16_t)left >> 3));
    M_Gaiji(
        bank->rows[selected == 256 ? 128 : selected], offset,
        (uint16_t)left & 7, color);
    Draw_ChargerSetColor(color);
    Draw_ChargerDisable();
}

void Draw_GaijiString(
    const GAIJI *const bank, const int16_t left, const int16_t top,
    const int16_t step, const uint8_t *glyphs, const uint8_t color)
{
    uint16_t offset = (uint16_t)((uint16_t)top * 80u);
    uint16_t x = (uint16_t)left;
    while (*glyphs != 0) {
        offset = (uint16_t)(offset + (x >> 3));
        const uint16_t shift = x & 7;
        M_Gaiji(bank->rows[*glyphs++], offset, shift, color);
        x = (uint16_t)(shift + (uint16_t)step);
    }
    Draw_ChargerSetColor(color);
    Draw_ChargerDisable();
}

void Draw_Text(
    const DRAW_TEXT_GLYPH *const glyphs, const int32_t count,
    const int16_t left, const int16_t top, const uint16_t col_and_fx)
{
    ASSERT(count >= 0 && left >= 0);
    ASSERT(count == 0 || glyphs != nullptr);
    const uint16_t weight = (col_and_fx >> 4) & 3;
    const uint16_t spacing = (col_and_fx >> 6) & 7;
    int32_t x = left;
    for (int32_t i = 0; i < count; i++) {
        const DRAW_TEXT_GLYPH *const glyph = &glyphs[i];
        const int32_t width = glyph->wide ? 16 : 8;
        if (x > VIDEO_WIDTH - width) {
            break;
        }
        uint16_t rows[16];
        for (size_t y = 0; y < 16; y++) {
            uint16_t row = glyph->rows[y];
            ASSERT(glyph->wide || (row & 255) == 0);
            if (weight == 1 || weight == 3) {
                row |= (uint16_t)(row << 1);
            }
            if (weight >= 2) {
                const uint16_t before = row;
                row |= (uint16_t)(row << 1);
                row &= (uint16_t)~((uint16_t)(before ^ row) << 1);
            }
            rows[y] = row;
        }
        M_Gaiji(
            rows, (uint16_t)((uint16_t)top * 80u + (uint32_t)x / 8),
            (uint16_t)x & 7, col_and_fx);
        x += width + spacing;
    }
    Draw_ChargerSetColor(col_and_fx);
    Draw_ChargerDisable();
}
