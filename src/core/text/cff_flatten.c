#include "core/text/cff_flatten.h"

#include "core/base/utils.h"

#include <math.h>
#include <stdlib.h>

#define M_FLATTEN_SPAN 0x7f0000
#define M_FLATTEN_DEPTH 5

typedef int32_t M_AXIS[4];

static bool M_RunsOneWay(const M_AXIS a)
{
    return (a[0] <= a[1] && a[1] <= a[2] && a[2] <= a[3])
        || (a[3] <= a[2] && a[2] <= a[1] && a[1] <= a[0]);
}

static bool M_LiesNearThirds(const M_AXIS a, const int32_t tolerance)
{
    const int32_t span = abs(a[3] - a[0]);
    return abs(span - 3 * abs(a[1] - a[0])) <= tolerance
        && abs(2 * span - 3 * abs(a[2] - a[0])) <= tolerance;
}

static int32_t M_Half(const int32_t a, const int32_t b)
{
    return (int32_t)floor(((double)a + (double)b) / 2.0);
}

static void M_SplitCubic(const M_AXIS a, M_AXIS first, M_AXIS second)
{
    const int32_t middle = M_Half(a[1], a[2]);
    first[0] = a[0];
    first[1] = M_Half(a[0], a[1]);
    second[2] = M_Half(a[2], a[3]);
    second[3] = a[3];
    first[2] = M_Half(first[1], middle);
    second[1] = M_Half(middle, second[2]);
    first[3] = M_Half(first[2], second[1]);
    second[0] = first[3];
}

static void M_FlattenSmall(
    const M_AXIS x, const M_AXIS y, const int32_t depth,
    const int32_t tolerance, const TEXT_CFF_FLATTEN_POINT origin,
    const TEXT_CFF_FLATTEN_POINT *const end,
    TEXT_CFF_FLATTEN_LINE_TO *const line_to, void *const user)
{
    const bool flat = M_RunsOneWay(x) && M_RunsOneWay(y)
        && M_LiesNearThirds(x, tolerance) && M_LiesNearThirds(y, tolerance);
    if (depth == M_FLATTEN_DEPTH || flat) {
        const int32_t point_x = x[3] * 256 + origin.x;
        const int32_t point_y = y[3] * 256 + origin.y;
        const TEXT_CFF_FLATTEN_POINT point = { point_x, point_y };
        line_to(user, end != nullptr ? *end : point);
        return;
    }
    M_AXIS x1;
    M_AXIS x2;
    M_AXIS y1;
    M_AXIS y2;
    M_SplitCubic(x, x1, x2);
    M_SplitCubic(y, y1, y2);
    M_FlattenSmall(
        x1, y1, depth + 1, tolerance, origin, nullptr, line_to, user);
    M_FlattenSmall(x2, y2, depth + 1, tolerance, origin, end, line_to, user);
}

void TextCffFlatten_Cubic(
    const int32_t x[4], const int32_t y[4], const int32_t flatness,
    TEXT_CFF_FLATTEN_LINE_TO *const line_to, void *const user)
{
    TEXT_CFF_FLATTEN_POINT low = { x[0], y[0] };
    TEXT_CFF_FLATTEN_POINT high = low;
    for (int32_t i = 1; i < 4; i++) {
        low = (TEXT_CFF_FLATTEN_POINT) { MIN(low.x, x[i]), MIN(low.y, y[i]) };
        high =
            (TEXT_CFF_FLATTEN_POINT) { MAX(high.x, x[i]), MAX(high.y, y[i]) };
    }
    if (high.x - low.x >= M_FLATTEN_SPAN || high.y - low.y >= M_FLATTEN_SPAN) {
        M_AXIS x1;
        M_AXIS x2;
        M_AXIS y1;
        M_AXIS y2;
        M_SplitCubic(x, x1, x2);
        M_SplitCubic(y, y1, y2);
        TextCffFlatten_Cubic(x1, y1, flatness, line_to, user);
        TextCffFlatten_Cubic(x2, y2, flatness, line_to, user);
        return;
    }
    M_AXIS sx;
    M_AXIS sy;
    for (int32_t i = 0; i < 4; i++) {
        sx[i] = (x[i] - low.x) / 256;
        sy[i] = (y[i] - low.y) / 256;
    }
    const int32_t coarse = flatness / 256;
    const int32_t tolerance = MAX(coarse / 4 + coarse / 8, 8);
    const TEXT_CFF_FLATTEN_POINT end = { x[3], y[3] };
    M_FlattenSmall(sx, sy, 0, tolerance, low, &end, line_to, user);
}

int32_t TextCffFlatten_GetFlatness(const int32_t ppem)
{
    const int64_t lines = (int64_t)ppem * 4 * 65536;
    if (lines <= 8 * 65536) {
        return 0x9000;
    }
    if (lines < 50 * 65536) {
        return 0x19000 + (int32_t)((lines - 8 * 65536) * 0x1861861 >> 30);
    }
    return 0x19000;
}
