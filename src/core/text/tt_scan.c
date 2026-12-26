#include "core/text/tt_scan.h"

#include "core/base/memory.h"

#include <stdlib.h>

// Longest piece walked in one go, in 1/64 subpixels.
#define M_MAX_SPAN 0xc80

typedef struct {
    int64_t x0;
    int64_t y0;
    int64_t x1;
    int64_t y1;
    int64_t x2;
    int64_t y2;
} M_SPLINE;

static int32_t M_BitLength(int64_t value)
{
    value = llabs(value);
    int32_t bits = 0;
    for (; value > 0; value >>= 1) {
        bits++;
    }
    return bits;
}

// Rounds num / den half away from zero.
static int64_t M_Divide(const int64_t num, const int64_t den)
{
    const int64_t half = (num < 0) == (den < 0) ? den / 2 : -(den / 2);
    return den != 0 ? (num + half) / den : 0;
}

// The first subpixel centre past v, upward when up.
static int64_t M_NextCentre(const int64_t v, const bool up)
{
    return up ? ((v + 32) & ~(int64_t)63) + 32 : ((v - 33) & ~(int64_t)63) + 32;
}

// Walks a monotone piece from its start through the centres, column by
// column and row by row, on the sign of its implicit function
// F = (v x - u y)^2 + 2 c (by x - bx y), mirrored to run up and right.
static void M_Walk(
    const M_SPLINE *const s, TEXT_TT_SCAN_PIECE *const piece, void *const user)
{
    const bool down = s->y2 <= s->y0;
    const bool left = s->x2 <= s->x0;
    const int64_t sy = down ? -1 : 1;
    const int64_t sx = left ? -1 : 1;
    const int64_t cy = M_NextCentre(s->y0, !down);
    const int64_t cx = M_NextCentre(s->x0, !left);
    const int64_t row_end =
        down ? ((s->y2 + 32) >> 6) - 1 : ((s->y2 - 33) >> 6) + 1;
    const int64_t column_end =
        left ? ((s->x2 + 32) >> 6) - 1 : ((s->x2 - 33) >> 6) + 1;
    const int64_t rows = sy * (row_end - (cy >> 6));
    const int64_t columns = sx * (column_end - (cx >> 6));
    int64_t oy = sy * (cy - s->y0);
    int64_t ox = sx * (cx - s->x0);
    int64_t ay = sy * (s->y2 - s->y0);
    int64_t by = sy * (s->y1 - s->y0);
    int64_t ax = sx * (s->x2 - s->x0);
    int64_t bx = sx * (s->x1 - s->x0);
    int64_t c = (ay * bx - ax * by) * 2;
    const int32_t bits = M_BitLength(c) + M_BitLength(ax > ay ? ax : ay);
    const int32_t shift = bits >= 36 ? 3 : bits >= 33 ? 2 : bits >= 30 ? 1 : 0;
    if (shift > 0) {
        const int64_t half = (int64_t)1 << (shift - 1);
        ax = (ax + half) >> shift;
        ay = (ay + half) >> shift;
        bx = (bx + half) >> shift;
        by = (by + half) >> shift;
        ox = (ox + half) >> shift;
        oy = (oy + half) >> shift;
        c = (ay * bx - ax * by) * 2;
    }
    const int64_t step = (int64_t)64 >> shift;
    const int64_t u = ax - 2 * bx;
    const int64_t v = ay - 2 * by;
    // Short pieces keep F exact; longer ones keep F / (2 step), its start
    // rounded down.
    int64_t f;
    int64_t dx;
    int64_t dy;
    int64_t xx;
    int64_t yy;
    int64_t xy;
    int64_t limit_x;
    int64_t limit_y;
    if (M_BitLength(ax > ay ? ax : ay) < 8) {
        const int64_t g = step * step;
        f = (v * ox - u * oy) * (v * ox - u * oy) + 2 * c * (by * ox - bx * oy);
        dx = step * ((step + 2 * ox) * v * v - 2 * u * v * oy + 2 * c * by);
        dy = step * ((step + 2 * oy) * u * u - 2 * u * v * ox - 2 * c * bx);
        xx = 2 * v * v * g;
        yy = 2 * u * u * g;
        xy = -2 * u * v * g;
        limit_x = v * v * g;
        limit_y = u * u * g;
    } else {
        const int64_t start_x = (v * v / 2) * ox - u * v * oy + c * by;
        const int64_t start_y = (u * u / 2) * oy - c * bx;
        f = (start_x >> (6 - shift)) * ox + (start_y >> (6 - shift)) * oy;
        dx = (ox + step / 2) * v * v - u * v * oy + c * by;
        dy = (oy + step / 2) * u * u - u * v * ox - c * bx;
        xx = v * v * step;
        yy = u * u * step;
        xy = -u * v * step;
        limit_x = xx / 2;
        limit_y = yy / 2;
    }
    f += left != down;
    int32_t *const xs = Mem_AllocArr((size_t)(rows > 0 ? rows : 1), 4);
    int64_t column = 0;
    for (int64_t row = 0; row < rows;) {
        bool across = false;
        if (column < columns) {
            across = c >= 1 ? f < 0 || limit_y < dy : !(f < 0 || limit_x < dx);
        }
        if (across) {
            column++;
            f += dx;
            dx += xx;
            dy += xy;
            continue;
        }
        const int64_t x = cx + sx * (64 * column - 32);
        xs[down ? rows - 1 - row : row] = (int32_t)x;
        row++;
        f += dy;
        dx += xy;
        dy += yy;
    }
    const int32_t points[6] = {
        (int32_t)s->x0, (int32_t)s->y0, (int32_t)s->x1,
        (int32_t)s->y1, (int32_t)s->x2, (int32_t)s->y2,
    };
    const int64_t first = down ? (cy >> 6) - rows + 1 : cy >> 6;
    piece(user, points, (int32_t)first, (int32_t)rows, xs);
    Mem_Free(xs);
}

static void M_Piece(
    const M_SPLINE *const s, TEXT_TT_SCAN_PIECE *const piece, void *const user)
{
    const bool straight =
        (s->y2 - s->y1) * (s->x1 - s->x0) == (s->y1 - s->y0) * (s->x2 - s->x1);
    if (!straight) {
        M_Walk(s, piece, user);
        return;
    }
    const int32_t points[6] = {
        (int32_t)s->x0, (int32_t)s->y0, (int32_t)s->x1,
        (int32_t)s->y1, (int32_t)s->x2, (int32_t)s->y2,
    };
    piece(user, points, 0, 0, nullptr);
}

// Cuts at a turn in y, then in x, then halves pieces that are too long.
static void M_Split(
    M_SPLINE s, TEXT_TT_SCAN_PIECE *const piece, void *const user)
{
    while (true) {
        const int64_t dx0 = s.x1 - s.x0;
        const int64_t dx1 = s.x2 - s.x1;
        const int64_t dy0 = s.y1 - s.y0;
        const int64_t dy1 = s.y2 - s.y1;
        M_SPLINE head;
        if ((dy0 > 0 && dy1 < 0) || (dy0 < 0 && dy1 > 0)) {
            const int64_t den = dy0 - dy1;
            const int64_t ax = s.x0 + M_Divide(dx0 * dy0, den);
            const int64_t bx = s.x1 + M_Divide(dx1 * dy0, den);
            const int64_t mx = ax + M_Divide((bx - ax) * dy0, den);
            const int64_t my = s.y0 + M_Divide(dy0 * dy0, den);
            head = (M_SPLINE) { s.x0, s.y0, ax, my, mx, my };
            s = (M_SPLINE) { mx, my, bx, my, s.x2, s.y2 };
        } else if ((dx0 > 0 && dx1 < 0) || (dx0 < 0 && dx1 > 0)) {
            const int64_t den = dx0 - dx1;
            const int64_t ay = s.y0 + M_Divide(dy0 * dx0, den);
            const int64_t by = s.y1 + M_Divide(dy1 * dx0, den);
            const int64_t my = ay + M_Divide((by - ay) * dx0, den);
            const int64_t mx = s.x0 + M_Divide(dx0 * dx0, den);
            head = (M_SPLINE) { s.x0, s.y0, mx, ay, mx, my };
            s = (M_SPLINE) { mx, my, mx, by, s.x2, s.y2 };
        } else if (
            llabs(s.x2 - s.x0) > M_MAX_SPAN
            || llabs(s.y2 - s.y0) > M_MAX_SPAN) {
            const int64_t ax = (s.x0 + s.x1) >> 1;
            const int64_t ay = (s.y0 + s.y1) >> 1;
            const int64_t bx = (s.x1 + s.x2) >> 1;
            const int64_t by = (s.y1 + s.y2) >> 1;
            const int64_t mx = (ax + bx) >> 1;
            const int64_t my = (ay + by) >> 1;
            head = (M_SPLINE) { s.x0, s.y0, ax, ay, mx, my };
            s = (M_SPLINE) { mx, my, bx, by, s.x2, s.y2 };
        } else {
            break;
        }
        M_Split(head, piece, user);
    }
    M_Piece(&s, piece, user);
}

void TextTtScan_Spline(
    const int32_t points[6], TEXT_TT_SCAN_PIECE *const piece, void *const user)
{
    const M_SPLINE spline = {
        points[0], points[1], points[2], points[3], points[4], points[5],
    };
    M_Split(spline, piece, user);
}
