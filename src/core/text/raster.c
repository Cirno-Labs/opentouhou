#include "core/text/raster.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/text/cff_hints.h"
#include "core/text/cff_scan.h"
#include "core/text/font.h"
#include "core/text/ligatures.h"
#include "core/text/tt_scan.h"

#include <SDL3_ttf/SDL_ttf.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_OUTLINE_H

#include <limits.h>
#include <math.h>
#include <string.h>

#define M_LOAD_FLAGS (FT_LOAD_NO_AUTOHINT | FT_LOAD_TARGET_NORMAL)
#define M_CFF_LOAD_FLAGS (FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING)

#define M_OVERSCALE 4
// How far GDI's synthetic italic shifts a row right per row above the
// baseline, measured from GDI on Windows: its PostScript rasterizer
// slants CFF outlines less than its TrueType one slants quadratic ones.
#define M_CFF_SLANT 0.177
#define M_TRUETYPE_SLANT (1.0 / 3.0)

typedef struct {
    uint8_t *levels;
    int32_t width;
    int32_t height;
    int32_t left;
    int32_t top;
} M_LEVELS;

static uint8_t M_Coverage(
    const FT_Bitmap *const bitmap, const int32_t x, const int32_t y)
{
    if (x < 0 || x >= (int32_t)bitmap->width) {
        return 0;
    }
    const uint8_t *const row = bitmap->buffer + (ptrdiff_t)y * bitmap->pitch;
    if (bitmap->pixel_mode == FT_PIXEL_MODE_MONO) {
        return (row[x / 8] & (0x80 >> (x % 8))) != 0 ? 255 : 0;
    }
    return bitmap->num_grays > 1
        ? (uint8_t)((uint32_t)row[x] * 255 / (bitmap->num_grays - 1))
        : 0;
}

static void M_Embolden(M_LEVELS *const levels)
{
    for (int32_t y = 0; y < levels->height; y++) {
        uint8_t *const row = levels->levels + (size_t)y * (size_t)levels->width;
        for (int32_t x = levels->width - 1; x > 0; x--) {
            const int32_t sum = row[x] + row[x - 1];
            row[x] = (uint8_t)(sum < 16 ? sum : 16);
        }
    }
}

typedef struct {
    double x;
    double y;
} M_POINT;

typedef struct {
    M_POINT p[3];
    bool conic;
    // GDI's crossings of a TrueType spline piece, one per subpixel row from
    // first_row, in 1/64 subpixels; without them the curve is sampled.
    int32_t first_row;
    int32_t row_count;
    int32_t *xs;
} M_EDGE;

typedef struct {
    int32_t x;
    int32_t y;
    bool on;
} M_SPLINE_POINT;

typedef struct {
    M_EDGE *edges;
    int32_t count;
    int32_t capacity;
    M_POINT pen;
} M_EDGES;

typedef struct {
    double x0;
    double x1;
    int32_t direction;
} M_CROSSING;

static M_POINT M_Point(const FT_Vector *const vector)
{
    return (M_POINT) { (double)vector->x, (double)vector->y };
}

static M_POINT M_Lerp(const M_POINT a, const M_POINT b, const double t)
{
    return (M_POINT) { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
}

static void M_AddEdge(M_EDGES *const edges, const M_EDGE edge)
{
    if (edges->count == edges->capacity) {
        edges->capacity = edges->capacity != 0 ? edges->capacity * 2 : 64;
        edges->edges = Mem_ReallocArr(
            edges->edges, (size_t)edges->capacity, sizeof(M_EDGE));
    }
    edges->edges[edges->count++] = edge;
}

static void M_AddConic(
    M_EDGES *const edges, const M_POINT a, const M_POINT b, const M_POINT c)
{
    const double turn = a.y - 2.0 * b.y + c.y;
    const double t = turn != 0.0 ? (a.y - b.y) / turn : 0.0;
    if (t <= 0.0 || t >= 1.0) {
        M_AddEdge(edges, (M_EDGE) { .p = { a, b, c }, .conic = true });
        return;
    }
    const M_POINT ab = M_Lerp(a, b, t);
    const M_POINT bc = M_Lerp(b, c, t);
    const M_POINT middle = M_Lerp(ab, bc, t);
    M_AddEdge(edges, (M_EDGE) { .p = { a, ab, middle }, .conic = true });
    M_AddEdge(edges, (M_EDGE) { .p = { middle, bc, c }, .conic = true });
}

static int M_MoveTo(const FT_Vector *const to, void *const user)
{
    ((M_EDGES *)user)->pen = M_Point(to);
    return 0;
}

static int M_LineTo(const FT_Vector *const to, void *const user)
{
    M_EDGES *const edges = user;
    const M_POINT end = M_Point(to);
    M_AddEdge(edges, (M_EDGE) { .p = { edges->pen, end } });
    edges->pen = end;
    return 0;
}

static int M_ConicTo(
    const FT_Vector *const control, const FT_Vector *const to, void *const user)
{
    M_EDGES *const edges = user;
    const M_POINT end = M_Point(to);
    M_AddConic(edges, edges->pen, M_Point(control), end);
    edges->pen = end;
    return 0;
}

static int M_CubicTo(
    const FT_Vector *const control1, const FT_Vector *const control2,
    const FT_Vector *const to, void *const user)
{
    M_EDGES *const edges = user;
    const M_POINT p[4] = {
        edges->pen,
        M_Point(control1),
        M_Point(control2),
        M_Point(to),
    };
    enum { PIECES = 16 };
    M_POINT start = p[0];
    for (int32_t i = 1; i <= PIECES; i++) {
        M_POINT points[2];
        for (int32_t j = 0; j < 2; j++) {
            const double t = (i - 0.5 * j) / PIECES;
            const M_POINT ab = M_Lerp(p[0], p[1], t);
            const M_POINT bc = M_Lerp(p[1], p[2], t);
            const M_POINT cd = M_Lerp(p[2], p[3], t);
            points[j] = M_Lerp(M_Lerp(ab, bc, t), M_Lerp(bc, cd, t), t);
        }
        const M_POINT end = points[0];
        const M_POINT middle = points[1];
        const M_POINT control = {
            2.0 * middle.x - 0.5 * (start.x + end.x),
            2.0 * middle.y - 0.5 * (start.y + end.y),
        };
        M_AddConic(edges, start, control, end);
        start = end;
    }
    edges->pen = p[3];
    return 0;
}

static double M_ConicX(const M_EDGE *const edge, const double y)
{
    const M_POINT *const p = edge->p;
    const double a = p[0].y - 2.0 * p[1].y + p[2].y;
    const double b = 2.0 * (p[1].y - p[0].y);
    const double c = p[0].y - y;
    double t;
    if (fabs(a) < 1e-12) {
        t = -c / b;
    } else {
        const double root = sqrt(fmax(b * b - 4.0 * a * c, 0.0));
        const double q = -0.5 * (b + (b < 0.0 ? -root : root));
        const double t0 = q / a;
        const double t1 = q != 0.0 ? c / q : t0;
        t = fabs(t0 - 0.5) <= fabs(t1 - 0.5) ? t0 : t1;
    }
    t = fmin(fmax(t, 0.0), 1.0);
    const double u = 1.0 - t;
    return u * u * p[0].x + 2.0 * u * t * p[1].x + t * t * p[2].x;
}

static double M_PieceX(const M_EDGE *const edge, const double y)
{
    const double row = (y * M_OVERSCALE - 32.0) / 64.0 - edge->first_row;
    if (row >= 0.0 && row < edge->row_count) {
        return edge->xs[(int32_t)row] / (double)M_OVERSCALE;
    }
    return M_ConicX(edge, y);
}

static int32_t M_Cross(
    const M_EDGE *const edge, const double y, M_CROSSING *const out)
{
    const M_POINT start = edge->p[0];
    const M_POINT end = edge->p[edge->conic ? 2 : 1];
    if (start.y == end.y) {
        if (start.y != y || edge->p[1].y != y) {
            return 0;
        }
        const double x0 = fmin(start.x, end.x);
        const double x1 = fmax(start.x, end.x);
        *out = (M_CROSSING) { .x0 = x0, .x1 = x1 };
        return 1;
    }
    const double low = fmin(start.y, end.y);
    const double high = fmax(start.y, end.y);
    if (y < low || y > high) {
        return 0;
    }
    double x;
    if (y == start.y) {
        x = start.x;
    } else if (y == end.y) {
        x = end.x;
    } else if (edge->xs != nullptr) {
        x = M_PieceX(edge, y);
    } else if (edge->conic) {
        x = M_ConicX(edge, y);
    } else {
        x = start.x + (end.x - start.x) * (y - start.y) / (end.y - start.y);
    }
    const int32_t direction = y == high ? 0 : end.y > start.y ? 1 : -1;
    *out = (M_CROSSING) { .x0 = x, .x1 = x, .direction = direction };
    return 1;
}

static int M_CompareCrossings(const void *const a, const void *const b)
{
    const double x0 = ((const M_CROSSING *)a)->x0;
    const double x1 = ((const M_CROSSING *)b)->x0;
    return (x0 > x1) - (x0 < x1);
}

static void M_SampleEdges(
    const M_EDGES *const edges, const FT_Pos x0, const FT_Pos y1,
    const int32_t width, const int32_t height, const bool bold,
    M_LEVELS *const out)
{
    out->width = width + bold;
    out->height = height;
    out->levels = Mem_AllocArrZ((size_t)out->width, (size_t)height);
    M_CROSSING *const crossings =
        Mem_AllocArr((size_t)edges->count + 1, sizeof(M_CROSSING));
    const double step = 64.0 / M_OVERSCALE;
    for (int32_t row = 0; row < height * M_OVERSCALE; row++) {
        const double y = (double)y1 - step * (row + 0.5);
        int32_t count = 0;
        for (int32_t i = 0; i < edges->count; i++) {
            count += M_Cross(&edges->edges[i], y, &crossings[count]);
        }
        qsort(crossings, (size_t)count, sizeof(M_CROSSING), M_CompareCrossings);
        uint8_t *const levels =
            out->levels + (size_t)(row / M_OVERSCALE) * (size_t)out->width;
        int32_t next = 0;
        int32_t winding = 0;
        for (int32_t column = 0; column < width * M_OVERSCALE; column++) {
            const double x = (double)x0 + step * (column + 0.5);
            while (next < count && crossings[next].x0 <= x) {
                winding += crossings[next++].direction;
            }
            bool on = false;
            for (int32_t i = 0; i < next && !on; i++) {
                on = crossings[i].x1 >= x;
            }
            levels[column / M_OVERSCALE] += winding != 0 || on;
        }
    }
    Mem_Free(crossings);
}

static void M_SampleBox(
    const M_EDGES *const edges, const FT_Pos x0, const FT_Pos y0,
    const FT_Pos x1, const FT_Pos y1, const bool bold, M_LEVELS *const out)
{
    const int32_t width = (int32_t)((x1 - x0) / 64);
    const int32_t height = (int32_t)((y1 - y0) / 64);
    *out = (M_LEVELS) { .left = (int32_t)(x0 / 64), .top = (int32_t)(y1 / 64) };
    if (width != 0 && height != 0) {
        M_SampleEdges(edges, x0, y1, width, height, bold, out);
    }
}

static M_POINT M_Subpixels(const int32_t x, const int32_t y)
{
    return (M_POINT) { x / (double)M_OVERSCALE, y / (double)M_OVERSCALE };
}

static void M_AddPiece(
    void *const user, const int32_t points[6], const int32_t first_row,
    const int32_t row_count, const int32_t *const xs)
{
    M_EDGES *const edges = user;
    const M_POINT a = M_Subpixels(points[0], points[1]);
    const M_POINT b = M_Subpixels(points[2], points[3]);
    const M_POINT c = M_Subpixels(points[4], points[5]);
    if (xs == nullptr) {
        M_AddEdge(edges, (M_EDGE) { .p = { a, c } });
        return;
    }
    const size_t size = (size_t)(row_count > 0 ? row_count : 1);
    int32_t *const copy = Mem_AllocArr(size, sizeof(int32_t));
    memcpy(copy, xs, (size_t)row_count * sizeof(int32_t));
    const M_EDGE edge = {
        .p = { a, b, c },
        .conic = true,
        .first_row = first_row,
        .row_count = row_count,
        .xs = copy,
    };
    M_AddEdge(edges, edge);
}

static bool M_IsQuadratic(const FT_Outline *const outline)
{
    for (int32_t i = 0; i < outline->n_points; i++) {
        if (FT_CURVE_TAG(outline->tags[i]) == FT_CURVE_TAG_CUBIC) {
            return false;
        }
    }
    return true;
}

static int32_t M_CollectContour(
    const FT_Outline *const outline, const int32_t start, const int32_t end,
    M_SPLINE_POINT *const points)
{
    // At 4 x 4 subpixels the on-curve point that two off-curve points in
    // a row imply between them stays exact.
    int32_t count = 0;
    for (int32_t i = start; i < end; i++) {
        const int32_t next = i + 1 < end ? i + 1 : start;
        const FT_Vector a = outline->points[i];
        const FT_Vector b = outline->points[next];
        const bool a_on = FT_CURVE_TAG(outline->tags[i]) == FT_CURVE_TAG_ON;
        const bool b_on = FT_CURVE_TAG(outline->tags[next]) == FT_CURVE_TAG_ON;
        points[count++] = (M_SPLINE_POINT) {
            .x = (int32_t)a.x * M_OVERSCALE,
            .y = (int32_t)a.y * M_OVERSCALE,
            .on = a_on,
        };
        if (!a_on && !b_on) {
            points[count++] = (M_SPLINE_POINT) {
                .x = (int32_t)(a.x + b.x) * (M_OVERSCALE / 2),
                .y = (int32_t)(a.y + b.y) * (M_OVERSCALE / 2),
                .on = true,
            };
        }
    }
    return count;
}

static void M_WalkContour(
    const M_SPLINE_POINT *const points, const int32_t count,
    M_EDGES *const edges)
{
    // A contour of only off-curve points starts at the point implied
    // between its first two, as FreeType's does.
    int32_t first = 0;
    while (first < count && !points[first].on) {
        first++;
    }
    for (int32_t k = 0; first < count && k < count;) {
        const M_SPLINE_POINT a = points[(first + k) % count];
        const M_SPLINE_POINT b = points[(first + k + 1) % count];
        if (b.on) {
            const M_POINT from = M_Subpixels(a.x, a.y);
            const M_POINT to = M_Subpixels(b.x, b.y);
            M_AddEdge(edges, (M_EDGE) { .p = { from, to } });
            k++;
            continue;
        }
        const M_SPLINE_POINT c = points[(first + k + 2) % count];
        const int32_t spline[6] = { a.x, a.y, b.x, b.y, c.x, c.y };
        TextTtScan_Spline(spline, M_AddPiece, edges);
        k += 2;
    }
}

static void M_DecomposeQuadratic(
    const FT_Outline *const outline, M_EDGES *const edges)
{
    const size_t size = (size_t)outline->n_points * 2 + 1;
    M_SPLINE_POINT *const points = Mem_AllocArr(size, sizeof(*points));
    int32_t start = 0;
    for (int32_t contour = 0; contour < outline->n_contours; contour++) {
        const int32_t end = outline->contours[contour] + 1;
        const int32_t count = M_CollectContour(outline, start, end, points);
        M_WalkContour(points, count, edges);
        start = end;
    }
    Mem_Free(points);
}

static RESULT M_SampleOutline(
    FT_GlyphSlot const slot, const bool bold, M_LEVELS *const out)
{
    FT_Outline *const outline = &slot->outline;
    FT_BBox box;
    FT_Outline_Get_CBox(outline, &box);
    const FT_Pos x0 = box.xMin & -64;
    const FT_Pos y0 = box.yMin & -64;
    const FT_Pos x1 = (box.xMax + 63) & -64;
    const FT_Pos y1 = (box.yMax + 63) & -64;
    M_EDGES edges = {};
    const FT_Outline_Funcs funcs = {
        .move_to = M_MoveTo,
        .line_to = M_LineTo,
        .conic_to = M_ConicTo,
        .cubic_to = M_CubicTo,
    };
    if (M_IsQuadratic(outline)) {
        M_DecomposeQuadratic(outline, &edges);
    } else if (FT_Outline_Decompose(outline, &funcs, &edges) != 0) {
        Mem_Free(edges.edges);
        return FAIL("Cannot rasterize GDI glyph");
    }
    M_SampleBox(&edges, x0, y0, x1, y1, bold, out);
    for (int32_t i = 0; i < edges.count; i++) {
        Mem_Free(edges.edges[i].xs);
    }
    Mem_Free(edges.edges);
    return OK;
}

static void M_SampleCffOutline(
    const TEXT_CFF_HINTS_OUTLINE *const outline, const bool italic,
    const int32_t widen, M_LEVELS *const out)
{
    *out = (M_LEVELS) {};
    if (outline->point_count == 0) {
        return;
    }
    const double slant = italic ? M_CFF_SLANT : 0.0;
    double low_x = INFINITY;
    double low_y = INFINITY;
    double high_x = -INFINITY;
    double high_y = -INFINITY;
    for (int32_t i = 0; i < outline->point_count; i++) {
        const TEXT_CFF_HINTS_POINT p = outline->points[i];
        low_x = fmin(low_x, p.x + p.y * slant);
        high_x = fmax(high_x, p.x + p.y * slant);
        low_y = fmin(low_y, p.y);
        high_y = fmax(high_y, p.y);
    }
    int32_t x0 = (int32_t)floor(low_x);
    int32_t y0 = (int32_t)floor(low_y);
    int32_t x1 = (int32_t)ceil(high_x);
    int32_t y1 = (int32_t)ceil(high_y);
    if (x1 == x0 || y1 == y0) {
        return;
    }
    // Dropout control may turn on a subpixel just past the outline.
    const TEXT_CFF_SCAN_BOX box = {
        x0 - 1,
        y1 + 1,
        x1 - x0 + 2 + widen,
        y1 - y0 + 2,
    };
    uint8_t *const counts =
        Mem_AllocArrZ((size_t)box.width, (size_t)box.height);
    TextCffScan_Count(outline, slant, widen, box, counts);
    for (int32_t y = 0; y < box.height; y++) {
        for (int32_t x = 0; x < box.width; x++) {
            if (counts[(size_t)y * (size_t)box.width + (size_t)x] != 0) {
                x0 = MIN(x0, box.left + x);
                x1 = MAX(x1, box.left + x + 1);
                y0 = MIN(y0, box.top - y - 1);
                y1 = MAX(y1, box.top - y);
            }
        }
    }
    *out = (M_LEVELS) {
        .levels = Mem_AllocArrZ((size_t)(x1 - x0), (size_t)(y1 - y0)),
        .width = x1 - x0,
        .height = y1 - y0,
        .left = x0,
        .top = y1,
    };
    for (int32_t y = 0; y < out->height; y++) {
        const uint8_t *const row = counts
            + (size_t)(box.top - y1 + y) * (size_t)box.width
            + (size_t)(x0 - box.left);
        memcpy(
            out->levels + (size_t)y * (size_t)out->width, row,
            (size_t)(x1 - x0));
    }
    Mem_Free(counts);
}

static RESULT M_QuantizeBitmap(
    FT_GlyphSlot const slot, const bool bold, M_LEVELS *const out)
{
    FAIL_IF(
        FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL) != 0,
        "Cannot rasterize GDI glyph");
    const FT_Bitmap *const bitmap = &slot->bitmap;
    *out = (M_LEVELS) { .left = slot->bitmap_left, .top = slot->bitmap_top };
    if (bitmap->width == 0 || bitmap->rows == 0) {
        return OK;
    }
    FAIL_IF(
        bitmap->pixel_mode != FT_PIXEL_MODE_MONO
            && bitmap->pixel_mode != FT_PIXEL_MODE_GRAY,
        "Unsupported GDI glyph bitmap");
    out->width = (int32_t)bitmap->width + bold;
    out->height = (int32_t)bitmap->rows;
    out->levels = Mem_AllocArrZ((size_t)out->width, (size_t)out->height);
    for (int32_t y = 0; y < out->height; y++) {
        for (int32_t x = 0; x < out->width; x++) {
            const int32_t coverage = M_Coverage(bitmap, x, y);
            out->levels[(size_t)y * (size_t)out->width + (size_t)x] =
                (uint8_t)(coverage * 17 / 256);
        }
    }
    return OK;
}

static void M_BrightenCff(M_LEVELS *const levels)
{
    const size_t count = (size_t)levels->width * (size_t)levels->height;
    for (size_t i = 0; i < count; i++) {
        const uint8_t level = levels->levels[i];
        levels->levels[i] =
            level != 0 && level < 16 ? (uint8_t)(level + 1) : level;
    }
}

static RESULT M_LoadHinted(FT_Face const face, const uint32_t index)
{
    // GDI scales font units to 1/64 pixels rounding halves up, FreeType
    // away from zero: each hinted point of a TrueType outline moves by the
    // difference, zero but at a tie below zero. A whole scale has no ties.
    const FT_Fixed scale[2] = {
        face->size->metrics.x_scale,
        face->size->metrics.y_scale,
    };
    FT_Vector *units = nullptr;
    int32_t count = 0;
    if (((scale[0] | scale[1]) & 0xffff) != 0
        && FT_Load_Glyph(face, index, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0
        && face->glyph->format == FT_GLYPH_FORMAT_OUTLINE
        && M_IsQuadratic(&face->glyph->outline)) {
        count = face->glyph->outline.n_points;
        units = Mem_AllocArr((size_t)count, sizeof(*units));
        memcpy(
            units, face->glyph->outline.points, (size_t)count * sizeof(*units));
    }
    const bool loaded = FT_Load_Glyph(face, index, M_LOAD_FLAGS) == 0;
    const FT_Outline *const hinted = &face->glyph->outline;
    if (loaded && units != nullptr && hinted->n_points == count) {
        for (int32_t i = 0; i < count; i++) {
            FT_Vector *const at = &hinted->points[i];
            FT_Pos *const point[2] = { &at->x, &at->y };
            const FT_Pos unit[2] = { units[i].x, units[i].y };
            for (int32_t axis = 0; axis < 2; axis++) {
                const int64_t product = (int64_t)unit[axis] * scale[axis];
                const FT_Pos up = (FT_Pos)((product + 0x8000) >> 16);
                *point[axis] += up - FT_MulFix(unit[axis], scale[axis]);
            }
        }
    }
    Mem_Free(units);
    FAIL_IF(!loaded, "Cannot load GDI glyph");
    return OK;
}

// Whether the glyph loaded into face is a CFF outline that font fits with
// its own hinter.
static bool M_IsCffOutline(const FONT *const font, FT_Face const face)
{
    return Font_GetCffHints(font) != nullptr
        && face->glyph->format == FT_GLYPH_FORMAT_OUTLINE;
}

// Whether font draws bold by emboldening glyphs of a face that is not
// bold.
static bool M_IsSyntheticBold(const FONT *const font, FT_Face const face)
{
    return (TTF_GetFontStyle(Font_GetTtf(font)) & TTF_STYLE_BOLD) != 0
        && (face->style_flags & FT_STYLE_FLAG_BOLD) == 0;
}

static RESULT M_RenderGlyph(
    const FONT *const font, const uint32_t index, SDL_Surface **const out,
    int32_t *const left, int32_t *const top)
{
    *out = nullptr;
    FT_Face const face = Font_GetRasterFace(font);
    const TEXT_CFF_HINTS *const hints = Font_GetCffHints(font);
    if (hints != nullptr) {
        const bool loaded = FT_Load_Glyph(face, index, M_CFF_LOAD_FLAGS) == 0;
        FAIL_IF(!loaded, "Cannot load GDI glyph");
    } else {
        MUST(M_LoadHinted(face, index));
    }
    const bool cff = M_IsCffOutline(font, face);
    TEXT_CFF_HINTS_OUTLINE fitted = {};
    if (cff) {
        MUST(TextCffHints_Fit(
            hints, index, face->size->metrics.y_ppem, face->units_per_EM,
            &fitted));
    }
    const uint32_t style = TTF_GetFontStyle(Font_GetTtf(font));
    const bool bold = M_IsSyntheticBold(font, face);
    const bool italic = (style & TTF_STYLE_ITALIC) != 0
        && (face->style_flags & FT_STYLE_FLAG_ITALIC) == 0;
    M_LEVELS levels = {};
    // The CFF scan does the bold itself, by smearing its samples.
    bool bold_done = false;
    if (fitted.point_count > 0) {
        const float em = Font_GetAdvanceEm(font);
        const int32_t widen = bold ? TextCffScan_BoldWidth(em) : 0;
        M_SampleCffOutline(&fitted, italic, widen, &levels);
        TextCffHints_FreeOutline(&fitted);
        bold_done = widen > 0;
    } else if (face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
        if (italic) {
            const double share = cff ? M_CFF_SLANT : M_TRUETYPE_SLANT;
            const FT_Fixed shift = (FT_Fixed)(share * 65536);
            const FT_Matrix slant = { 65536, shift, 0, 65536 };
            FT_Outline_Transform(&face->glyph->outline, &slant);
        }
        MUST(M_SampleOutline(face->glyph, bold, &levels));
    } else {
        MUST(M_QuantizeBitmap(face->glyph, bold, &levels));
    }
    if (cff && levels.levels != nullptr) {
        M_BrightenCff(&levels);
    }
    if (bold && !bold_done) {
        M_Embolden(&levels);
    }
    *left = levels.left;
    *top = levels.top;
    if (levels.levels == nullptr) {
        return OK;
    }
    SDL_Surface *const surface =
        SDL_CreateSurface(levels.width, levels.height, SDL_PIXELFORMAT_RGBA32);
    if (surface == nullptr) {
        Mem_Free(levels.levels);
        return FAIL("Cannot create GDI glyph pixels: %s", SDL_GetError());
    }
    for (int32_t y = 0; y < levels.height; y++) {
        for (int32_t x = 0; x < levels.width; x++) {
            const int32_t level =
                levels.levels[(size_t)y * (size_t)levels.width + (size_t)x];
            uint8_t *const pixel = (uint8_t *)surface->pixels
                + (size_t)y * (size_t)surface->pitch + (size_t)x * 4;
            pixel[0] = pixel[1] = pixel[2] = 255;
            pixel[3] = (uint8_t)((level * 255 + 8) / 16);
        }
    }
    Mem_Free(levels.levels);
    *out = surface;
    return OK;
}

RESULT TextRaster_Glyph(
    const FONT *const font, const uint32_t index, SDL_Surface **const out,
    int32_t *const offset_x, int32_t *const offset_y)
{
    int32_t left = 0;
    int32_t top = 0;
    MUST(M_RenderGlyph(font, index, out, &left, &top));
    FT_Face const face = Font_GetRasterFace(font);
    const FT_Glyph_Metrics *const metrics = &face->glyph->metrics;
    *offset_x = left - (int32_t)floorf((float)metrics->horiBearingX / 64.0f);
    *offset_y = (int32_t)ceilf((float)metrics->horiBearingY / 64.0f) - top;
    return OK;
}

static bool M_IsLatin(const uint32_t c)
{
    return (c >= 32 && c <= 126) || (c >= 0xa0 && c <= 0x24f);
}

bool TextRaster_IsSimple(
    const FONT *const font, const char *const text, const size_t size)
{
    const uint32_t style = TTF_GetFontStyle(Font_GetTtf(font));
    if ((style & TTF_STYLE_UNDERLINE) != 0) {
        return false;
    }
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t c = SDL_StepUTF8(&cursor, &remaining);
        const bool latin = M_IsLatin(c);
        const bool punctuation = (c >= 0x2000 && c <= 0x200a)
            || (c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205e);
        const bool symbols =
            (c >= 0x2100 && c <= 0x23ff) || (c >= 0x2460 && c <= 0x27bf);
        const bool kana = (c >= 0x3000 && c <= 0x3029)
            || (c >= 0x3030 && c <= 0x3098) || (c >= 0x309b && c <= 0x30ff);
        const bool kanji = c >= 0x3400 && c <= 0x9fff;
        const bool fullwidth = c >= 0xff01 && c <= 0xffef;
        if (!latin && !punctuation && !symbols && !kana && !kanji
            && !fullwidth) {
            return false;
        }
    }
    return true;
}

static const FONT *M_CodePointFont(
    const FONT *const font, const uint32_t code_point)
{
    for (const FONT *f = font; f != nullptr; f = Font_GetFallback(f)) {
        if (FT_Get_Char_Index(Font_GetRasterFace(f), code_point) != 0) {
            return f;
        }
    }
    return font;
}

static RESULT M_Advance(
    const FONT *const font, const uint32_t index, int32_t *const advance)
{
    FT_Face const face = Font_GetRasterFace(font);
    FAIL_IF(
        FT_Load_Glyph(face, index, M_LOAD_FLAGS) != 0,
        "Cannot measure GDI glyph");
    const bool bold = M_IsSyntheticBold(font, face);
    if (face->glyph->format == FT_GLYPH_FORMAT_BITMAP
        && FT_IS_FIXED_WIDTH(face)) {
        // GDI fits fixed-pitch bitmap advances to whole half-width cells.
        const int32_t fitted = (int32_t)((face->glyph->advance.x + 32) / 64);
        FT_Fixed space = 0;
        if (FT_Get_Advance(
                face, FT_Get_Char_Index(face, 32), M_LOAD_FLAGS, &space)
            == 0) {
            const int32_t cell = (int32_t)((space + 32768) / 65536);
            if (cell > 0) {
                *advance = ((fitted + cell / 2) / cell) * cell + bold;
                return OK;
            }
        }
    }
    const float em = Font_GetAdvanceEm(font);
    FT_Fixed units = 0;
    if (em > 0.0f
        && FT_Get_Advance(face, index, FT_LOAD_NO_SCALE, &units) == 0) {
        const double scaled = (double)units * em / face->units_per_EM;
        // GDI rounds a CFF glyph's advance after adding the bold to it.
        const bool cff_bold = bold && M_IsCffOutline(font, face);
        const double extra = cff_bold ? TextCffScan_BoldAdvance(em) : 0.0;
        *advance = (int32_t)floor(scaled + extra + 0.5) + (bold && !cff_bold);
        return OK;
    }
    *advance = (int32_t)((face->glyph->advance.x + 32) / 64) + bold;
    return OK;
}

RESULT TextRaster_MeasureSimple(
    const FONT *const font, const char *const text, const size_t size,
    int32_t *const width, int32_t *const height)
{
    int64_t pen = 0;
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t code_point = SDL_StepUTF8(&cursor, &remaining);
        const FONT *const f = M_CodePointFont(font, code_point);
        int32_t advance = 0;
        MUST(M_Advance(
            f, FT_Get_Char_Index(Font_GetRasterFace(f), code_point), &advance));
        pen += advance;
        FAIL_IF(pen > INT32_MAX, "GDI text exceeds the image limit");
    }
    *width = (int32_t)pen;
    const int32_t line = TTF_GetFontHeight(Font_GetTtf(font));
    *height = MAX(line, Font_GetCellBottom(font));
    return OK;
}

typedef struct {
    const FONT *font;
    uint32_t index;
} M_GLYPH;

static void M_AppendRun(
    const FONT *const font, const bool shaped, uint32_t *const run,
    const int32_t count, M_GLYPH *const glyphs, int32_t *const written)
{
    const TEXT_LIGATURES *const ligatures =
        shaped ? Font_GetLigatures(font) : nullptr;
    const int32_t formed = ligatures != nullptr
        ? TextLigatures_Apply(ligatures, run, count)
        : count;
    for (int32_t i = 0; i < formed; i++) {
        glyphs[(*written)++] = (M_GLYPH) { font, run[i] };
    }
}

static bool M_IsShaped(
    const FONT *const font, const char *const text, const size_t size)
{
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t code_point = SDL_StepUTF8(&cursor, &remaining);
        if (FT_Get_Char_Index(Font_GetRasterFace(font), code_point) == 0) {
            return true;
        }
    }
    return false;
}

static M_GLYPH *M_GetGlyphs(
    const FONT *const font, const char *const text, const size_t size,
    int32_t *const count)
{
    M_GLYPH *const glyphs = Mem_AllocArr(size, sizeof(M_GLYPH));
    uint32_t *const run = Mem_AllocArr(size, sizeof(uint32_t));
    const bool shaped = M_IsShaped(font, text, size);
    int32_t written = 0;
    int32_t run_count = 0;
    const FONT *run_font = nullptr;
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t code_point = SDL_StepUTF8(&cursor, &remaining);
        const FONT *const f = M_CodePointFont(font, code_point);
        const bool latin = M_IsLatin(code_point);
        if (run_count > 0 && (!latin || f != run_font)) {
            M_AppendRun(run_font, shaped, run, run_count, glyphs, &written);
            run_count = 0;
        }
        const uint32_t index =
            FT_Get_Char_Index(Font_GetRasterFace(f), code_point);
        if (latin) {
            run_font = f;
            run[run_count++] = index;
        } else {
            glyphs[written++] = (M_GLYPH) { f, index };
        }
    }
    if (run_count > 0) {
        M_AppendRun(run_font, shaped, run, run_count, glyphs, &written);
    }
    Mem_Free(run);
    *count = written;
    return glyphs;
}

typedef struct {
    SDL_Surface *pixels;
    int32_t left;
    int32_t top;
} M_PLACED;

static RESULT M_PlaceGlyphs(
    const FONT *const font, const M_GLYPH *const glyphs, const int32_t count,
    M_PLACED *const placed, int32_t *const right)
{
    int32_t pen = 0;
    for (int32_t i = 0; i < count; i++) {
        const FONT *const f = glyphs[i].font;
        const uint32_t index = glyphs[i].index;
        int32_t advance = 0;
        MUST(M_Advance(f, index, &advance));
        SDL_Surface *glyph = nullptr;
        int32_t glyph_left = 0;
        int32_t glyph_top = 0;
        MUST(M_RenderGlyph(f, index, &glyph, &glyph_left, &glyph_top));
        int32_t top = TTF_GetFontAscent(Font_GetTtf(font)) - glyph_top;
        top += Font_GetFallbackDrop(font, f);
        placed[i] = (M_PLACED) { glyph, pen + glyph_left, top };
        if (glyph != nullptr) {
            *right = MAX(*right, pen + glyph_left + glyph->w);
        }
        pen += advance;
    }
    return OK;
}

static void M_DrawPlaced(
    SDL_Surface *const surface, const M_PLACED *const placed,
    const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        const SDL_Surface *const glyph = placed[i].pixels;
        if (glyph == nullptr) {
            continue;
        }
        for (int32_t y = 0; y < glyph->h; y++) {
            const int32_t yy = placed[i].top + y;
            if (yy < 0 || yy >= surface->h) {
                continue;
            }
            for (int32_t x = 0; x < glyph->w; x++) {
                const int32_t xx = placed[i].left + x;
                if (xx < 0 || xx >= surface->w) {
                    continue;
                }
                const uint8_t alpha = ((const uint8_t *)glyph->pixels)
                    [(size_t)y * glyph->pitch + (size_t)x * 4 + 3];
                uint8_t *const pixel = (uint8_t *)surface->pixels
                    + (size_t)yy * surface->pitch + (size_t)xx * 4;
                pixel[0] = pixel[1] = pixel[2] = 255;
                pixel[3] = alpha > pixel[3] ? alpha : pixel[3];
            }
        }
    }
}

RESULT TextRaster_RenderSimple(
    const FONT *const font, const char *const text, const size_t size,
    SDL_Surface **const out, int32_t *const left)
{
    *out = nullptr;
    *left = 0;
    int32_t width = 0;
    int32_t height = 0;
    MUST(TextRaster_MeasureSimple(font, text, size, &width, &height));
    int32_t count = 0;
    M_GLYPH *const glyphs = M_GetGlyphs(font, text, size, &count);
    M_PLACED *const placed = Mem_AllocArrZ((size_t)count, sizeof(M_PLACED));
    int32_t right = width;
    RESULT result = M_PlaceGlyphs(font, glyphs, count, placed, &right);
    int32_t start = 0;
    for (int32_t i = 0; i < count; i++) {
        if (placed[i].pixels != nullptr && placed[i].left < start) {
            start = placed[i].left;
        }
    }
    for (int32_t i = 0; i < count; i++) {
        placed[i].left -= start;
    }
    SDL_Surface *surface = nullptr;
    if (IS_OK(result)) {
        surface =
            SDL_CreateSurface(right - start, height, SDL_PIXELFORMAT_RGBA32);
        if (surface == nullptr) {
            result = FAIL("Cannot create GDI text pixels: %s", SDL_GetError());
        }
    }
    if (IS_OK(result)) {
        M_DrawPlaced(surface, placed, count);
    }
    for (int32_t i = 0; i < count; i++) {
        SDL_DestroySurface(placed[i].pixels);
    }
    Mem_Free(placed);
    Mem_Free(glyphs);
    if (!IS_OK(result)) {
        return result;
    }
    *out = surface;
    *left = start;
    return OK;
}
