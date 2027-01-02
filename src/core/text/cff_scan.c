#include "core/text/cff_scan.h"

#include "core/base/memory.h"

#include <math.h>
#include <stdlib.h>

#define M_OVERSCALE 4
// How much GDI's synthetic bold adds to a CFF glyph's advance, as a share
// of the em, measured from GDI on Windows.
#define M_BOLD_SHARE 0.0225
// Brings the bold widening a pixel wider each time the extra advance
// passes 0.705 of a pixel past a whole one, as GDI does.
#define M_BOLD_STEP 0.295
// Keeps a crossing that lands on a centre with the run that starts there.
#define M_EPSILON 1e-9

// A line in subpixels, across (a) and along (b) the scan direction.
typedef struct {
    double a0;
    double b0;
    double a1;
    double b1;
} M_LINE;

typedef struct {
    double a;
    int32_t direction;
} M_CROSSING;

typedef struct {
    uint8_t *mask;
    int32_t columns;
    int32_t rows;
} M_GRID;

static int M_CompareCrossings(const void *const a, const void *const b)
{
    const double x = ((const M_CROSSING *)a)->a;
    const double y = ((const M_CROSSING *)b)->a;
    return (x > y) - (x < y);
}

static void M_Set(
    const M_GRID *const grid, const bool rows, const int32_t line,
    const int32_t k)
{
    const int32_t x = rows ? k : line;
    const int32_t y = rows ? line : k;
    if (x >= 0 && x < grid->columns && y >= 0 && y < grid->rows) {
        grid->mask[(size_t)y * (size_t)grid->columns + (size_t)x] = 1;
    }
}

// Turns on the centres in each run of nonzero winding along a row (rows)
// or a column. A run that holds no centre turns on the one under its
// middle; only that dropout part runs along columns.
static void M_Scan(
    const M_LINE *const lines, const int32_t count, const int32_t length,
    const bool rows, const M_GRID *const grid, M_CROSSING *const crossings)
{
    for (int32_t line = 0; line < length; line++) {
        const double b = line + 0.5;
        int32_t found = 0;
        for (int32_t i = 0; i < count; i++) {
            const M_LINE *const l = &lines[i];
            const double low = fmin(l->b0, l->b1);
            const double high = fmax(l->b0, l->b1);
            if (b < low || b >= high) {
                continue;
            }
            const double t = (b - l->b0) / (l->b1 - l->b0);
            crossings[found++] = (M_CROSSING) {
                .a = l->a0 + t * (l->a1 - l->a0),
                .direction = l->b1 > l->b0 ? 1 : -1,
            };
        }
        qsort(crossings, (size_t)found, sizeof(M_CROSSING), M_CompareCrossings);
        int32_t winding = 0;
        double start = 0.0;
        for (int32_t i = 0; i < found; i++) {
            const int32_t next = winding + crossings[i].direction;
            if (winding == 0 && next != 0) {
                start = crossings[i].a;
            } else if (winding != 0 && next == 0) {
                const double end = crossings[i].a;
                const int32_t first = (int32_t)ceil(start - 0.5 - M_EPSILON);
                const int32_t last = (int32_t)ceil(end - 0.5 - M_EPSILON);
                if (last <= first) {
                    M_Set(grid, rows, line, (int32_t)floor((start + end) / 2));
                }
                for (int32_t k = first; rows && k < last; k++) {
                    M_Set(grid, rows, line, k);
                }
            }
            winding = next;
        }
    }
}

// Turns on each centre that has a covered one at most reach centres to
// its left in its row, as GDI emboldens the subpixels before it counts
// them.
static void M_Smear(const M_GRID *const grid, const int32_t reach)
{
    for (int32_t y = 0; y < grid->rows; y++) {
        uint8_t *const row = grid->mask + (size_t)y * (size_t)grid->columns;
        int32_t covered = -reach - 1;
        for (int32_t x = 0; x < grid->columns; x++) {
            if (row[x] != 0) {
                covered = x;
            }
            row[x] = x - covered <= reach;
        }
    }
}

void TextCffScan_Count(
    const TEXT_CFF_HINTS_OUTLINE *const outline, const double slant,
    const int32_t widen, const TEXT_CFF_SCAN_BOX box, uint8_t *const counts)
{
    const M_GRID grid = {
        .mask = Mem_AllocArrZ(
            (size_t)box.width * M_OVERSCALE, (size_t)box.height * M_OVERSCALE),
        .columns = box.width * M_OVERSCALE,
        .rows = box.height * M_OVERSCALE,
    };
    const int32_t count = outline->point_count;
    M_LINE *const across = Mem_AllocArr((size_t)count + 1, sizeof(M_LINE));
    M_LINE *const down = Mem_AllocArr((size_t)count + 1, sizeof(M_LINE));
    int32_t start = 0;
    for (int32_t i = 0; i < outline->contour_count; i++) {
        const int32_t end = outline->ends[i];
        for (int32_t j = start; j < end; j++) {
            const TEXT_CFF_HINTS_POINT p = outline->points[j];
            const TEXT_CFF_HINTS_POINT q =
                outline->points[j + 1 < end ? j + 1 : start];
            const double x0 = (p.x + p.y * slant - box.left) * M_OVERSCALE;
            const double y0 = (box.top - p.y) * M_OVERSCALE;
            const double x1 = (q.x + q.y * slant - box.left) * M_OVERSCALE;
            const double y1 = (box.top - q.y) * M_OVERSCALE;
            across[j] = (M_LINE) { x0, y0, x1, y1 };
            down[j] = (M_LINE) { y0, x0, y1, x1 };
        }
        start = end;
    }
    M_CROSSING *const crossings =
        Mem_AllocArr((size_t)count + 1, sizeof(M_CROSSING));
    M_Scan(across, start, grid.rows, true, &grid, crossings);
    M_Scan(down, start, grid.columns, false, &grid, crossings);
    if (widen > 0) {
        M_Smear(&grid, widen * M_OVERSCALE);
    }
    for (int32_t y = 0; y < box.height; y++) {
        for (int32_t x = 0; x < box.width; x++) {
            int32_t covered = 0;
            for (int32_t i = 0; i < M_OVERSCALE * M_OVERSCALE; i++) {
                const size_t row = (size_t)(y * M_OVERSCALE + i / M_OVERSCALE);
                const size_t column =
                    (size_t)(x * M_OVERSCALE + i % M_OVERSCALE);
                covered += grid.mask[row * (size_t)grid.columns + column];
            }
            counts[(size_t)y * (size_t)box.width + (size_t)x] =
                (uint8_t)covered;
        }
    }
    Mem_Free(crossings);
    Mem_Free(down);
    Mem_Free(across);
    Mem_Free(grid.mask);
}

int32_t TextCffScan_BoldWidth(const float em)
{
    // Measured from GDI on Windows: one pixel below 32 pixels to the em,
    // two below 76 and three below 121.
    return 1 + (int32_t)floor(em * M_BOLD_SHARE + M_BOLD_STEP);
}

double TextCffScan_BoldAdvance(const float em)
{
    return em * M_BOLD_SHARE;
}
