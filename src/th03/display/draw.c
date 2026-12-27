#include "th03/display/draw.h"

#include "th03/display/patterns.h"
#include "th03/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <stdlib.h>

typedef struct {
    int32_t x;
    int32_t step;
    uint32_t fraction;
    uint32_t phase;
} EDGE;

typedef struct {
    uint8_t end;
    int8_t direction;
    int64_t x;
    int64_t step;
} POLYGON_EDGE;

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

static EDGE M_Edge(const MATH16_VECTOR from, const MATH16_VECTOR to)
{
    const int32_t dy = MAX(1, (int32_t)to.y - from.y);
    const int32_t dx = (int32_t)to.x - from.x;
    const int32_t step = dx / dy - (dx % dy < 0 ? 1 : 0);
    const uint32_t fraction = dx < 0
        ? (65536u - (uint32_t)(-dx % dy) * 65536u / (uint32_t)dy) & 65535u
        : (uint32_t)(dx - step * dy) * 65536u / (uint32_t)dy;
    return (EDGE) { from.x, step, fraction, 32768 };
}

static void M_Next(EDGE *const edge)
{
    edge->phase += edge->fraction;
    edge->x += edge->step + (int32_t)(edge->phase >> 16);
    edge->phase &= 65535;
}

static uint8_t M_Outcode(const MATH16_VECTOR point, const CLIP *const clip)
{
    const uint8_t horizontal = point.x < clip->left //
        ? 1
        : point.x > clip->right //
            ? 2
            : 0;
    const uint8_t vertical = point.y < clip->top //
        ? 4
        : point.y > clip->bottom //
            ? 8
            : 0;
    return horizontal | vertical;
}

static void M_Cut(
    MATH16_VECTOR *const point, const MATH16_VECTOR other,
    const CLIP *const clip)
{
    const uint8_t code = M_Outcode(*point, clip);
    if (code == 0) {
        return;
    }
    if ((code & 3) != 0) {
        const int32_t x = (code & 1) != 0 ? clip->left : clip->right;
        const int32_t dx = (int32_t)point->x - other.x;
        if (dx == 0) {
            return;
        }
        const int32_t y = other.y + (x - other.x) * (point->y - other.y) / dx;
        *point = (MATH16_VECTOR) { (int16_t)x, (int16_t)y };
        if (y >= clip->top && y <= clip->bottom) {
            return;
        }
    }
    const int32_t y = point->y < clip->top ? clip->top : clip->bottom;
    const int32_t dy = (int32_t)point->y - other.y;
    if (dy != 0) {
        const int32_t x = other.x + (y - other.y) * (point->x - other.x) / dy;
        *point = (MATH16_VECTOR) { (int16_t)x, (int16_t)y };
    }
}

static void M_Swap(MATH16_VECTOR *const a, MATH16_VECTOR *const b)
{
    const MATH16_VECTOR saved = *a;
    *a = *b;
    *b = saved;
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

static void M_CircleFour(
    const CLIP *const clip, const MATH16_VECTOR center, const int32_t x,
    const int32_t y, const bool inside, const uint8_t color)
{
    if (inside || y != 0) {
        M_Dot(clip, center.x - x, center.y - y, color);
        M_Dot(clip, center.x + x, center.y - y, color);
    }
    CLIP lower = *clip;
    if (!inside) {
        lower.bottom--;
    }
    M_Dot(&lower, center.x - x, center.y + y, color);
    M_Dot(&lower, center.x + x, center.y + y, color);
}

static int32_t M_Floor(const int32_t value, const int32_t divisor)
{
    return value / divisor - (value % divisor < 0 ? 1 : 0);
}

static void M_Blit(
    const SPRITE_PIXEL pixel, const int32_t x, const int32_t y,
    const bool alpha, const bool altered)
{
    if (x < 0 || x >= VIDEO_WIDTH || y < 0 || y >= VIDEO_HEIGHT) {
        return;
    }
    if (alpha && !pixel.active) {
        return;
    }
    uint8_t color = pixel.color;
    if (!alpha && altered && !pixel.clear) {
        color |= 1;
    }
    Video_WritePixel(
        y * VIDEO_WIDTH + x, alpha && !pixel.clear ? 15 : 0, color);
}

static void M_Sprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top, const bool alpha, const bool flip)
{
    ASSERT(image < bank->count);
    const int32_t aligned = left / 8 * 8;
    const SPRITE_PIXEL *const pixels =
        bank->pixels + (size_t)image * bank->width * bank->height;
    for (size_t y = 0; y < bank->height; y++) {
        for (size_t x = 0; x < bank->width; x++) {
            M_Blit(
                pixels[y * bank->width + x],
                aligned + (int32_t)(flip ? bank->width - 1 - x : x),
                top + (int32_t)y, alpha, false);
        }
    }
}

static void M_Triangle(
    const CLIP *const clip, const MATH16_VECTOR points[3], const uint8_t color,
    const int8_t parity)
{
    MATH16_VECTOR p[3] = { points[0], points[1], points[2] };
    if (p[0].y >= p[1].y) {
        M_Swap(&p[0], &p[1]);
    }
    if (p[0].y >= p[2].y) {
        M_Swap(&p[0], &p[2]);
    }
    if (p[1].y >= p[2].y) {
        M_Swap(&p[1], &p[2]);
    }
    if (p[0].y > clip->bottom || p[2].y < clip->top) {
        return;
    }
    EDGE long_edge = M_Edge(p[0], p[2]);
    EDGE edge = M_Edge(p[0], p[1]);
    if (p[0].y == p[1].y) {
        edge = M_Edge(p[1], p[2]);
    }
    for (int32_t y = p[0].y; y <= p[2].y; y++) {
        if (y == p[1].y && p[0].y != p[1].y && p[1].y != p[2].y) {
            edge = M_Edge(p[1], p[2]);
        }
        if (y >= clip->top && y <= clip->bottom) {
            const int32_t left = MAX(clip->left, MIN(edge.x, long_edge.x));
            const int32_t right = MIN(clip->right, MAX(edge.x, long_edge.x));
            for (int32_t x = left; x <= right; x++) {
                if (parity < 0 || (x & 1) == parity) {
                    Draw_Pixel(x, y, color);
                }
            }
        }
        M_Next(&edge);
        M_Next(&long_edge);
    }
}

void Draw_Polygon(
    const MATH16_VECTOR *const points, const uint8_t count, const uint8_t color,
    const DRAW_BLEND blend)
{
    ASSERT(count >= 3);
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
                    Video_WritePixel(
                        row * VIDEO_WIDTH + x, blend == DRAW_OR ? 15 : 0,
                        color);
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

void Draw_Line(
    const CLIP *const clip, MATH16_VECTOR from, MATH16_VECTOR to,
    const uint8_t color)
{
    if ((M_Outcode(from, clip) & M_Outcode(to, clip)) != 0) {
        return;
    }
    M_Cut(&from, to, clip);
    if ((M_Outcode(from, clip) | M_Outcode(to, clip)) != 0) {
        M_Swap(&from, &to);
        M_Cut(&from, to, clip);
        if ((M_Outcode(from, clip) | M_Outcode(to, clip)) != 0) {
            return;
        }
    }
    if (from.x > to.x) {
        M_Swap(&from, &to);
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
    const bool inside = center.x - (int32_t)radius >= clip->left
        && center.x + (int32_t)radius <= clip->right
        && center.y - (int32_t)radius >= clip->top
        && center.y + (int32_t)radius <= clip->bottom;
    const int32_t shift = g_Video->mode == VIDEO_200_LINES ? 1 : 0;
    int32_t x = radius;
    int32_t y = 0;
    int32_t error = x;
    do {
        M_CircleFour(clip, center, x, y >> shift, inside, color);
        if (x != y) {
            M_CircleFour(clip, center, y, x >> shift, inside, color);
        }
        error -= y * 2 + 1;
        if (error < 0) {
            x--;
            error += x * 2;
        }
        y++;
    } while (x >= y);
}

void Draw_Triangle(
    const CLIP *const clip, const MATH16_VECTOR points[3], const uint8_t color)
{
    M_Triangle(clip, points, color, -1);
}

void Draw_StippledTriangle(
    const CLIP *const clip, const MATH16_VECTOR points[3], const uint8_t color,
    const bool odd_columns)
{
    M_Triangle(clip, points, color, odd_columns ? 1 : 0);
}

void Draw_Trapezoid(
    const CLIP *const clip, int16_t y1, int16_t left1, int16_t right1,
    int16_t y2, int16_t left2, int16_t right2, const uint8_t color)
{
    if (y1 < clip->top || y2 < clip->top) {
        return;
    }
    if (y1 > y2) {
        const int16_t saved_y = y1;
        const int16_t saved_left = left1;
        const int16_t saved_right = right1;
        y1 = y2;
        left1 = left2;
        right1 = right2;
        y2 = saved_y;
        left2 = saved_left;
        right2 = saved_right;
    }
    if (y1 > clip->bottom) {
        return;
    }
    y2 = MIN(y2, clip->bottom);
    EDGE a =
        M_Edge((MATH16_VECTOR) { left1, y1 }, (MATH16_VECTOR) { left2, y2 });
    EDGE b =
        M_Edge((MATH16_VECTOR) { right1, y1 }, (MATH16_VECTOR) { right2, y2 });
    for (int32_t y = y1; y <= y2; y++) {
        Draw_BoxFill(
            clip, MAX(clip->left, MIN(a.x, b.x)), y,
            MIN(clip->right, MAX(a.x, b.x)), y, color);
        M_Next(&a);
        M_Next(&b);
    }
}

void Draw_Sprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    M_Sprite(bank, image, left, top, true, false);
}

void Draw_OpaqueSprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    M_Sprite(bank, image, left, top, false, false);
}

void Draw_FlippedSprite(
    const SPRITE_BANK *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    M_Sprite(bank, image, left, top, true, true);
}

void Draw_Portrait(
    const SPRITE_BANK *const bank, const int16_t left, const int16_t top,
    const bool alpha, const bool altered, const bool flip)
{
    ASSERT(bank->width == 288 && bank->height == 184 && bank->count == 1);
    const int32_t aligned = M_Floor(left, 8) * 8;
    const int32_t row = M_Floor(top, 2);
    for (size_t y = 0; y < bank->height; y++) {
        for (size_t x = 0; x < bank->width; x++) {
            const size_t source_x = flip ? bank->width - 1 - x : x;
            M_Blit(
                bank->pixels[y * bank->width + source_x], aligned + (int32_t)x,
                row + (int32_t)y, alpha, altered);
        }
    }
}

void Draw_BattleSprite(
    const SPRITE_VIEW *const sprite, const CLIP *const clip, const int16_t left,
    const int16_t top, const int16_t monochrome, const DRAW_BLEND blend,
    const uint16_t mask)
{
    ASSERT(sprite->width > 0 && sprite->width % 16 == 0);
    ASSERT(sprite->stride >= sprite->width);
    int32_t x = left;
    int32_t width = sprite->width;
    int32_t right = x + width;
    const uint8_t *pixels = sprite->pixels;
    if (clip != nullptr && right >= clip->right) {
        if (x >= clip->right) {
            return;
        }
        do {
            right -= 16;
            width -= 16;
        } while (width > 0 && right >= clip->right);
    } else if (clip != nullptr && x < clip->left) {
        if (right < clip->left) {
            return;
        }
        do {
            x += 16;
            width -= 16;
            pixels += 16;
        } while (width > 0 && x < clip->left);
    }
    const int32_t physical_top = M_Floor(top, 2);
    for (int32_t y = 0; y < sprite->height && width > 0; y++) {
        for (int32_t column = 0; column < width; column++) {
            const uint8_t color = pixels[(size_t)y * sprite->stride + column];
            const int32_t px = x + column;
            const int32_t py = physical_top + y;
            const uint8_t bit =
                7 - ((uint16_t)px & 7) + (((uint16_t)px & 8) != 0 ? 8 : 0);
            const int32_t at = py * VIDEO_WIDTH + px;
            if (color != 0 && (mask & (1u << bit)) != 0 && px >= 0 && py >= 0
                && py < VIDEO_HEIGHT / 2 && at < VIDEO_PAGE_SIZE) {
                Video_WritePixel(
                    (uint32_t)at, monochrome < 0 && blend == DRAW_OR ? 15 : 0,
                    monochrome < 0 ? color : (uint8_t)monochrome);
            }
        }
    }
}

void Draw_Pattern(
    const BFNT *const bank, const uint16_t image, const int16_t left,
    const int16_t top)
{
    ASSERT(image < bank->count && bank->bits_per_pixel == 4);
    const uint8_t *const pixels =
        bank->pixels + (size_t)image * bank->width * bank->height;
    for (int32_t y = 0; y < bank->height; y++) {
        for (int32_t x = 0; x < bank->width; x++) {
            const uint8_t color = pixels[(size_t)y * bank->width + x];
            if (color != 0) {
                Draw_Pixel(left + x, top + y, color);
            }
        }
    }
}

void Draw_Picture(
    const PI_IMAGE *const picture, const int16_t left, const int16_t top,
    const bool interlaced)
{
    const int32_t step = interlaced ? 2 : 1;
    for (int32_t y = 0; y < picture->height; y += step) {
        for (int32_t x = 0; x < picture->width; x++) {
            Draw_Pixel(
                left + x, top + y / step,
                picture->pixels[(size_t)y * picture->width + x]);
        }
    }
}

void Draw_Text(
    const TEXT_GLYPH *const glyphs, const size_t count, const int16_t left,
    const int16_t top, const uint16_t effects, const bool fix_bold)
{
    const uint8_t weight = (effects >> 4) & 3;
    const int32_t lead = fix_bold ? 2 : 0;
    int32_t x = left;
    for (size_t i = 0; i < count; i++) {
        const TEXT_GLYPH *const glyph = &glyphs[i];
        ASSERT(glyph->advance == 8 || glyph->advance == 16);
        if (x > VIDEO_WIDTH - glyph->advance) {
            break;
        }
        for (int32_t y = 0; y < 16; y++) {
            // Bits 17..16 get the dots that the weight adds left of the cell.
            uint32_t row = glyph->rows[y];
            if (weight == 1 || weight == 3) {
                row |= row << 1;
            }
            if (weight >= 2) {
                const uint32_t before = row;
                row |= row << 1;
                row &= ~((before ^ row) << 1);
            }
            for (int32_t dot = -lead; dot < 16; dot++) {
                if (((row >> (15 - dot)) & 1) != 0) {
                    Draw_Pixel(x + dot, top + y, effects & 15);
                }
            }
        }
        x += glyph->advance + ((effects >> 6) & 7);
    }
}

void Draw_Pellet(const int16_t left, const int16_t top, const uint8_t cel)
{
    const int32_t word = M_Floor(left, 16);
    const uint16_t shifted = (uint16_t)(top * 64);
    uint16_t offset = (uint16_t)(word * 2 + shifted + (shifted >> 2));
    const uint8_t width = Math16_Wrap(offset) < 8 ? 16 : 32;
    const uint32_t *const rows =
        Patterns_GetShiftedPellet(cel, (uint16_t)left & 15);
    for (size_t y = 0; y < 4; y++, offset = (uint16_t)(offset + 80)) {
        for (size_t x = 0; x < width; x++) {
            const uint32_t index = (uint32_t)offset * 8 + x;
            if ((rows[y] & (0x80000000u >> x)) != 0
                && index < VIDEO_WIDTH * 200) {
                Video_WritePixel(index, 0, 15);
            }
        }
    }
}

void Draw_ScoreDigit(
    const int16_t left, const int16_t top, const uint8_t digit,
    const uint8_t color)
{
    if (digit >= 10) {
        return;
    }
    const uint8_t *const rows = Patterns_GetScoreDigit(digit);
    for (uint8_t y = 1; y < 8; y++) {
        for (uint8_t x = 0; x < 8; x++) {
            if ((rows[y] & (0x80 >> x)) != 0) {
                Draw_Pixel(left + x, top + y, color);
            }
        }
    }
}

void Draw_Number(
    int16_t left, const int16_t top, uint16_t value, const uint8_t color,
    const bool extra_zero)
{
    bool leading = true;
    for (uint16_t power = 10000; power != 0; power /= 10, left += 8) {
        const uint8_t digit = value / power;
        value %= power;
        if (digit != 0) {
            leading = false;
        }
        if (!leading || (power == 1 && extra_zero)) {
            Draw_ScoreDigit(left, top, digit, color);
        }
    }
    if (extra_zero) {
        Draw_ScoreDigit(left, top, 0, color);
    }
}
