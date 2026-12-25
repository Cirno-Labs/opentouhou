#include "core/text/cff_hints.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/text/cff_flatten.h"
#include "core/text/cff_table.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// Type 2 charstring operators: two-byte ones are 12 and a second byte,
// here 1200 plus that byte.
#define M_ESCAPE(op_) (1200 + (op_))
#define M_OP_HSTEM 1
#define M_OP_VSTEM 3
#define M_OP_VMOVETO 4
#define M_OP_RLINETO 5
#define M_OP_HLINETO 6
#define M_OP_VLINETO 7
#define M_OP_RRCURVETO 8
#define M_OP_CALLSUBR 10
#define M_OP_RETURN 11
#define M_OP_ENDCHAR 14
#define M_OP_HSTEMHM 18
#define M_OP_HINTMASK 19
#define M_OP_CNTRMASK 20
#define M_OP_RMOVETO 21
#define M_OP_HMOVETO 22
#define M_OP_VSTEMHM 23
#define M_OP_RCURVELINE 24
#define M_OP_RLINECURVE 25
#define M_OP_VVCURVETO 26
#define M_OP_HHCURVETO 27
#define M_OP_SHORTINT 28
#define M_OP_CALLGSUBR 29
#define M_OP_VHCURVETO 30
#define M_OP_HVCURVETO 31
#define M_OP_HFLEX M_ESCAPE(34)
#define M_OP_FLEX M_ESCAPE(35)
#define M_OP_HFLEX1 M_ESCAPE(36)
#define M_OP_FLEX1 M_ESCAPE(37)

// The limits of Type 2 charstrings: the argument stack, the stem hints
// and the nesting of subroutine calls.
#define M_MAX_STACK 48
#define M_MAX_STEMS 96
#define M_MASK_BYTES (M_MAX_STEMS / 8)
#define M_MAX_CALL_DEPTH 10

// A stem hint width of -20 marks a top edge at the hint's position, one of
// -21 a bottom edge 21 units below it.
#define M_GHOST_TOP (-20.0)
#define M_GHOST_BOTTOM (-21.0)

// The fitting below follows the Adobe rasterizer behind GDI's
// antialiased text. It works in device units, quarter pixels, from font
// units scaled by scale device units each, a pixel scale rounded to
// 1/65536 pixel per font unit, times four:
// - Each point, curve control points too, follows the stems of the hint
//   mask that was active when its charstring drew it: between two stem
//   edges linearly, outside all stems with the shift of the nearest edge.
// - A stem keeps its width, snapped to StemSnapH or StemSnapV when close,
//   less 1/32 pixel. One that starts below 200 font units puts its lower
//   edge on a quarter pixel, any other its upper edge, from a centre that
//   an odd width in whole pixels puts in a pixel's middle.
// - A horizontal stem edge in a blue zone moves to a whole pixel: that of
//   the zone's top for a top zone while BlueScale suppresses overshoots,
//   else that of its flat edge plus the overshoot that BlueShift and
//   BlueScale leave, in whole pixels.
// - core/text/cff_flatten splits the curves into lines.
#define M_DEVICE_PER_PIXEL 4.0
// A stem narrower than this many font units has no effect.
#define M_MIN_STEM_WIDTH 4.0
// A stem edge this close to an edge of a stem fitted before it, in font
// units, takes that edge's position.
#define M_MERGE_DISTANCE 2.0
// A stem that starts below this position, in font units, puts its lower
// edge on the grid; any other puts its upper edge there.
#define M_LOW_STEM 200.0
// The rasterizer narrows each stem by this many device units, and keeps a
// stem as wide as it is when that lies up to M_WIDTH_RANGE below.
#define M_WIDTH_MARGIN (8191.0 / 65536.0)
#define M_WIDTH_RANGE 0.1875
// A width snaps to the nearer StemSnapH or StemSnapV width when the
// standard width is at least M_SNAP_MIN_STD device units: one less than
// M_SNAP_DOWN below it, or one less than M_SNAP_UP above it, or above it
// within M_SNAP_RATIO times the width over the distance, plus one.
#define M_SNAP_MIN_STD 6.0
#define M_SNAP_DOWN (0xae01 / 65536.0)
#define M_SNAP_UP (0x5701 / 65536.0)
#define M_SNAP_RATIO (0x5700 / 65536.0)
// A ghost stem's edge lies this many device units inside its fitted
// position.
#define M_GHOST_INSET (4095.0 / 65536.0)
// The most that BlueScale takes off an overshoot, in device units.
#define M_OVERSHOOT_PULL (2.0 - 1.0 / 65536.0)
// The steepest that the map between two stem edges rises, in device units
// per font unit.
#define M_MAX_SLOPE (0x2ae14 / 65536.0)

// A stem hint: an edge pair from a to b on the x axis for a vertical stem,
// on the y axis for a horizontal one, in font units.
typedef struct {
    double a;
    double b;
    bool vertical;
} M_STEM;

typedef enum {
    M_POINT_MOVE,
    M_POINT_LINE,
    // The three points of a curve: two control points, then its end.
    M_POINT_CURVE,
} M_POINT_KIND;

// A point of the charstring's outline in font units, and the hint mask
// active when it was drawn: an index into the glyph's masks, or -1 for
// all stems.
typedef struct {
    double x;
    double y;
    int32_t mask;
    M_POINT_KIND kind;
} M_POINT;

struct TEXT_CFF_HINTS {
    TEXT_CFF_TABLE *table;
};

// The stems and outline of a glyph, as its charstring builds them.
typedef struct {
    const TEXT_CFF_TABLE *table;
    uint32_t glyph;
    const TEXT_CFF_TABLE_PRIVATE *private_dict;
    double stack[M_MAX_STACK];
    int32_t depth;
    M_STEM stems[M_MAX_STEMS];
    int32_t stem_count;
    uint8_t (*masks)[M_MASK_BYTES];
    int32_t mask_count;
    int32_t mask;
    M_POINT *points;
    int32_t point_count;
    double x;
    double y;
    bool width_read;
    bool ended;
    bool unsupported;
} M_GLYPH;

// A fitted stem: its edges in font units, and the positions that fitting
// gives them, also in font units. A ghost stem has one edge, given twice.
typedef struct {
    double lo;
    double fitted_lo;
    double hi;
    double fitted_hi;
    bool in_zone;
} M_FITTED;

// The fitted stems of one axis for one hint mask, by the middle of their
// edges, and the edge pairs of all its stems after merging.
typedef struct {
    M_FITTED stems[M_MAX_STEMS];
    int32_t count;
    double merged[2 * M_MAX_STEMS];
    int32_t merged_count;
} M_AXIS;

// Maps an axis in font units to device units: a value below edges[i] and
// not below edges[i - 1] maps to slopes[i] times it plus offsets[i].
typedef struct {
    double edges[2 * M_MAX_STEMS];
    double slopes[2 * M_MAX_STEMS + 1];
    double offsets[2 * M_MAX_STEMS + 1];
    int32_t count;
} M_MAP;

typedef struct {
    M_MAP x;
    M_MAP y;
    bool built;
} M_MASK_MAPS;

// The outline that fitting draws, with room for capacity points and
// contours, from pen.
typedef struct {
    TEXT_CFF_HINTS_OUTLINE *outline;
    int32_t point_capacity;
    int32_t contour_capacity;
    TEXT_CFF_FLATTEN_POINT pen;
} M_DRAWING;

// Drops the glyph's advance width from the bottom of the stack at the
// first operator that clears it, when that operator has the extra
// argument.
static void M_TakeWidth(M_GLYPH *const glyph, const bool extra)
{
    if (glyph->width_read) {
        return;
    }
    glyph->width_read = true;
    if (extra && glyph->depth > 0) {
        glyph->depth--;
        memmove(
            glyph->stack, glyph->stack + 1,
            sizeof(double) * (size_t)glyph->depth);
    }
}

static RESULT M_AddStems(M_GLYPH *const glyph, const bool vertical)
{
    M_TakeWidth(glyph, glyph->depth % 2 != 0);
    double position = 0.0;
    for (int32_t i = 0; i + 1 < glyph->depth; i += 2) {
        FAIL_IF(glyph->stem_count >= M_MAX_STEMS, "Too many CFF stem hints");
        const double a = position + glyph->stack[i];
        const double b = a + glyph->stack[i + 1];
        glyph->stems[glyph->stem_count++] = (M_STEM) { a, b, vertical };
        position = b;
    }
    glyph->depth = 0;
    return OK;
}

// Reads the bytes of a hintmask or cntrmask at at, after the vertical
// stems that its arguments add, and makes a hintmask the active mask.
static RESULT M_ReadMask(
    M_GLYPH *const glyph, const uint8_t *const code, const size_t size,
    size_t *const at, const bool hintmask)
{
    if (glyph->depth > 0) {
        MUST(M_AddStems(glyph, true));
    }
    M_TakeWidth(glyph, false);
    const size_t bytes = ((size_t)glyph->stem_count + 7) / 8;
    FAIL_IF(size - *at < bytes, "Cut CFF hint mask");
    if (hintmask) {
        const size_t count = (size_t)glyph->mask_count + 1;
        glyph->masks = Mem_ReallocArr(glyph->masks, count, M_MASK_BYTES);
        memset(glyph->masks[glyph->mask_count], 0, M_MASK_BYTES);
        memcpy(glyph->masks[glyph->mask_count], code + *at, bytes);
        glyph->mask = glyph->mask_count++;
    }
    *at += bytes;
    glyph->depth = 0;
    return OK;
}

static void M_AddPoint(
    M_GLYPH *const glyph, const double dx, const double dy,
    const M_POINT_KIND kind)
{
    glyph->x += dx;
    glyph->y += dy;
    const size_t count = (size_t)glyph->point_count + 1;
    glyph->points = Mem_ReallocArr(glyph->points, count, sizeof(M_POINT));
    glyph->points[glyph->point_count++] =
        (M_POINT) { glyph->x, glyph->y, glyph->mask, kind };
}

static void M_LineTo(M_GLYPH *const glyph, const double dx, const double dy)
{
    M_AddPoint(glyph, dx, dy, M_POINT_LINE);
}

static void M_AddCurve(M_GLYPH *const glyph, const double *const d)
{
    M_AddPoint(glyph, d[0], d[1], M_POINT_CURVE);
    M_AddPoint(glyph, d[2], d[3], M_POINT_CURVE);
    M_AddPoint(glyph, d[4], d[5], M_POINT_CURVE);
}

static void M_MoveTo(M_GLYPH *const glyph, const double dx, const double dy)
{
    M_AddPoint(glyph, dx, dy, M_POINT_MOVE);
    glyph->depth = 0;
}

// Draws lines along the axes in turn, the first one horizontal when
// horizontal is set.
static void M_AlternateLines(M_GLYPH *const glyph, bool horizontal)
{
    for (int32_t i = 0; i < glyph->depth; i++) {
        const double d = glyph->stack[i];
        M_LineTo(glyph, horizontal ? d : 0.0, horizontal ? 0.0 : d);
        horizontal = !horizontal;
    }
}

// Draws the curves of hvcurveto, from a horizontal tangent when
// horizontal is set, or vhcurveto: each one starts on the axis that the
// one before ends on, and the last may take a fifth argument.
static void M_AlternateCurves(M_GLYPH *const glyph, bool horizontal)
{
    const double *const s = glyph->stack;
    for (int32_t i = 0; glyph->depth - i >= 4;) {
        const double last = glyph->depth - i == 5 ? s[i + 4] : 0.0;
        double d[6] = { 0.0, s[i], s[i + 1], s[i + 2], s[i + 3], last };
        if (horizontal) {
            d[0] = s[i];
            d[1] = 0.0;
            d[4] = last;
            d[5] = s[i + 3];
        }
        M_AddCurve(glyph, d);
        i += glyph->depth - i == 5 ? 5 : 4;
        horizontal = !horizontal;
    }
}

// Draws the curves of hhcurveto, along x when horizontal is set, or
// vvcurveto: an odd first argument bends the first curve's start.
static void M_ParallelCurves(M_GLYPH *const glyph, const bool horizontal)
{
    const double *const s = glyph->stack;
    int32_t i = 0;
    double bend = 0.0;
    if (glyph->depth % 2 != 0) {
        bend = s[i++];
    }
    for (; glyph->depth - i >= 4; i += 4) {
        double d[6] = { bend, s[i], s[i + 1], s[i + 2], 0.0, s[i + 3] };
        if (horizontal) {
            d[0] = s[i];
            d[1] = bend;
            d[4] = s[i + 3];
            d[5] = 0.0;
        }
        M_AddCurve(glyph, d);
        bend = 0.0;
    }
}

// Draws the two curves of a flex operator, which a renderer may also
// draw as a line.
static RESULT M_Flex(M_GLYPH *const glyph, const int32_t op)
{
    const double *const s = glyph->stack;
    double d[12] = {};
    if (op == M_OP_FLEX && glyph->depth >= 12) {
        memcpy(d, s, sizeof(d));
    } else if (op == M_OP_HFLEX && glyph->depth >= 7) {
        const double hflex[12] = {
            s[0], 0.0, s[1], s[2], s[3], 0.0, s[4], 0.0, s[5], -s[2], s[6], 0.0,
        };
        memcpy(d, hflex, sizeof(d));
    } else if (op == M_OP_HFLEX1 && glyph->depth >= 9) {
        const double hflex1[12] = {
            s[0], s[1], s[2], s[3], s[4], 0.0,
            s[5], 0.0,  s[6], s[7], s[8], -(s[1] + s[3] + s[7]),
        };
        memcpy(d, hflex1, sizeof(d));
    } else if (op == M_OP_FLEX1 && glyph->depth >= 11) {
        memcpy(d, s, sizeof(double) * 10);
        double dx = 0.0;
        double dy = 0.0;
        for (int32_t i = 0; i < 10; i += 2) {
            dx += s[i];
            dy += s[i + 1];
        }
        const bool along_x = fabs(dx) > fabs(dy);
        d[10] = along_x ? s[10] : -dx;
        d[11] = along_x ? -dy : s[10];
    } else {
        return FAIL("Too few CFF flex arguments");
    }
    M_AddCurve(glyph, d);
    M_AddCurve(glyph, d + 6);
    glyph->depth = 0;
    return OK;
}

// Pushes the number at code[*at - 1], the byte b0 that starts it.
static RESULT M_PushNumber(
    M_GLYPH *const glyph, const uint8_t *const code, const size_t size,
    size_t *const at, const uint8_t b0)
{
    double value = 0.0;
    if (b0 == M_OP_SHORTINT) {
        FAIL_IF(size - *at < 2, "Cut CFF charstring number");
        value = (int16_t)((code[*at] << 8) | code[*at + 1]);
        *at += 2;
    } else if (b0 == 255) {
        FAIL_IF(size - *at < 4, "Cut CFF charstring number");
        const uint32_t raw = ((uint32_t)code[*at] << 24)
            | ((uint32_t)code[*at + 1] << 16) | ((uint32_t)code[*at + 2] << 8)
            | code[*at + 3];
        value = (int32_t)raw / 65536.0;
        *at += 4;
    } else if (b0 <= 246) {
        value = b0 - 139;
    } else {
        FAIL_IF(*at >= size, "Cut CFF charstring number");
        const int32_t magnitude = ((b0 - 247) & 3) * 256 + code[(*at)++] + 108;
        value = b0 <= 250 ? magnitude : -magnitude;
    }
    FAIL_IF(glyph->depth >= M_MAX_STACK, "CFF charstring stack overflow");
    glyph->stack[glyph->depth++] = value;
    return OK;
}

// Gives the code of the subroutine whose number is on top of the stack,
// a global one when global is set.
static RESULT M_GetSubr(
    M_GLYPH *const glyph, const bool global, const uint8_t **const code,
    size_t *const size)
{
    FAIL_IF(glyph->depth == 0, "CFF subroutine call without a number");
    const int32_t number = (int32_t)glyph->stack[--glyph->depth];
    return TextCffTable_GetSubr(
        glyph->table, glyph->glyph, global, number, code, size);
}

static RESULT M_Run(
    M_GLYPH *const glyph, const uint8_t *const code, const size_t size,
    const int32_t depth);

// Runs the operator op, which the stack holds the arguments of.
static RESULT M_RunOperator(
    M_GLYPH *const glyph, const int32_t op, const uint8_t *const code,
    const size_t size, size_t *const at, const int32_t depth)
{
    const double *const s = glyph->stack;
    const int32_t n = glyph->depth;
    const uint8_t *subr = nullptr;
    size_t subr_size = 0;
    switch (op) {
    case M_OP_HSTEM:
    case M_OP_HSTEMHM:
        return M_AddStems(glyph, false);
    case M_OP_VSTEM:
    case M_OP_VSTEMHM:
        return M_AddStems(glyph, true);
    case M_OP_HINTMASK:
    case M_OP_CNTRMASK:
        return M_ReadMask(glyph, code, size, at, op == M_OP_HINTMASK);
    case M_OP_RMOVETO:
        M_TakeWidth(glyph, n > 2);
        FAIL_IF(glyph->depth < 2, "Too few CFF rmoveto arguments");
        M_MoveTo(glyph, glyph->stack[0], glyph->stack[1]);
        return OK;
    case M_OP_HMOVETO:
    case M_OP_VMOVETO:
        M_TakeWidth(glyph, n > 1);
        FAIL_IF(glyph->depth < 1, "Too few CFF moveto arguments");
        M_MoveTo(
            glyph, op == M_OP_HMOVETO ? glyph->stack[0] : 0.0,
            op == M_OP_VMOVETO ? glyph->stack[0] : 0.0);
        return OK;
    case M_OP_RLINETO:
        for (int32_t i = 0; i + 1 < n; i += 2) {
            M_LineTo(glyph, s[i], s[i + 1]);
        }
        break;
    case M_OP_HLINETO:
    case M_OP_VLINETO:
        M_AlternateLines(glyph, op == M_OP_HLINETO);
        break;
    case M_OP_RRCURVETO:
        for (int32_t i = 0; i + 5 < n; i += 6) {
            M_AddCurve(glyph, s + i);
        }
        break;
    case M_OP_RCURVELINE: {
        int32_t i = 0;
        for (; n - i >= 8; i += 6) {
            M_AddCurve(glyph, s + i);
        }
        if (n - i >= 2) {
            M_LineTo(glyph, s[i], s[i + 1]);
        }
        break;
    }
    case M_OP_RLINECURVE: {
        int32_t i = 0;
        for (; n - i >= 8; i += 2) {
            M_LineTo(glyph, s[i], s[i + 1]);
        }
        if (n - i >= 6) {
            M_AddCurve(glyph, s + i);
        }
        break;
    }
    case M_OP_HHCURVETO:
    case M_OP_VVCURVETO:
        M_ParallelCurves(glyph, op == M_OP_HHCURVETO);
        break;
    case M_OP_HVCURVETO:
    case M_OP_VHCURVETO:
        M_AlternateCurves(glyph, op == M_OP_HVCURVETO);
        break;
    case M_OP_HFLEX:
    case M_OP_FLEX:
    case M_OP_HFLEX1:
    case M_OP_FLEX1:
        return M_Flex(glyph, op);
    case M_OP_CALLSUBR:
        MUST(M_GetSubr(glyph, false, &subr, &subr_size));
        return M_Run(glyph, subr, subr_size, depth + 1);
    case M_OP_CALLGSUBR:
        MUST(M_GetSubr(glyph, true, &subr, &subr_size));
        return M_Run(glyph, subr, subr_size, depth + 1);
    case M_OP_ENDCHAR:
        M_TakeWidth(glyph, n == 1 || n == 5);
        // Four arguments compose the glyph of two others (seac).
        glyph->unsupported = glyph->depth >= 4;
        glyph->ended = true;
        break;
    default:
        glyph->unsupported = true;
        glyph->ended = true;
        break;
    }
    glyph->depth = 0;
    return OK;
}

// Runs the charstring or subroutine code until its return or the glyph's
// end.
static RESULT M_Run(
    M_GLYPH *const glyph, const uint8_t *const code, const size_t size,
    const int32_t depth)
{
    FAIL_IF(depth > M_MAX_CALL_DEPTH, "CFF subroutines nest too deep");
    size_t at = 0;
    while (at < size && !glyph->ended) {
        const uint8_t b0 = code[at++];
        if (b0 >= 32 || b0 == M_OP_SHORTINT) {
            MUST(M_PushNumber(glyph, code, size, &at, b0));
            continue;
        }
        if (b0 == M_OP_RETURN) {
            return OK;
        }
        int32_t op = b0;
        if (b0 == 12) {
            FAIL_IF(at >= size, "Cut CFF charstring operator");
            op = M_ESCAPE(code[at++]);
        }
        MUST(M_RunOperator(glyph, op, code, size, &at, depth));
    }
    return OK;
}

// Rounds value, in device units, to a whole device unit.
static double M_RoundDevice(const double value)
{
    return floor(value + 0.5);
}

// Rounds value, in device units, to a whole pixel.
static double M_RoundPixel(const double value)
{
    return floor((value + 2.0) / M_DEVICE_PER_PIXEL) * M_DEVICE_PER_PIXEL;
}

static double M_FloorPixel(const double value)
{
    return floor(value / M_DEVICE_PER_PIXEL) * M_DEVICE_PER_PIXEL;
}

// Gives the width in device units, device, of a stem width font units
// wide, snapped to a snap width of widths that lies close enough: the
// lower one, unless the upper one is more than twice as close.
static double M_SnapWidth(
    const TEXT_CFF_TABLE_WIDTHS *const widths, const double width,
    const double device, const double scale)
{
    if (widths->snap_count < 2 || widths->standard * scale < M_SNAP_MIN_STD) {
        return device;
    }
    double lower = -1.0;
    double upper = -1.0;
    for (int32_t i = 0; i < widths->snap_count; i++) {
        const double snap = widths->snaps[i];
        if (snap == width) {
            return device;
        }
        if (snap < width && snap > lower) {
            lower = snap;
        } else if (snap > width && (upper < 0.0 || snap < upper)) {
            upper = snap;
        }
    }
    const bool up =
        upper >= 0.0 && (lower < 0.0 || (upper - width) * 2.0 < width - lower);
    const double snapped = (up ? upper : lower) * scale;
    if (snapped < device) {
        return device - snapped < M_SNAP_DOWN ? snapped : device;
    }
    const double distance = snapped - device;
    const bool near = distance < M_SNAP_UP
        || device < M_SNAP_RATIO * (device / distance + 1.0);
    return near ? snapped : device;
}

// Gives half the width, in font units, that a stem keeps whose half
// width is half font units, whose width is device device units, and
// snapped once snapped: snapped rounded to a device unit and narrowed,
// or its own width when that lies close below it.
static double M_HalfWidth(
    const double half, const double device, const double snapped,
    const double scale)
{
    const double rounded = M_RoundDevice(fabs(snapped));
    double kept = 1.0 - M_WIDTH_MARGIN;
    if (rounded > 1.0) {
        const double high = rounded - M_WIDTH_MARGIN;
        const double low = rounded - M_WIDTH_MARGIN - M_WIDTH_RANGE;
        if (fabs(device) >= low && fabs(device) <= high) {
            return fabs(half);
        }
        kept = fabs(snapped) <= high ? fmax(fabs(snapped), low) : high;
    }
    return kept / scale / 2.0;
}

// Gives the fitted centre, in device units, of a stem centred at centre,
// width device units wide, that starts at position in font units and is
// width_units wide: it puts one edge on the grid from a centre that an
// odd count of whole pixels puts on a pixel's middle and an even count on
// a pixel's edge.
static double M_RoundCentre(
    const double centre, const double width, const double position,
    const double width_units)
{
    const double half = width / 2.0;
    const double whole = M_RoundPixel(width);
    const bool low = position < M_LOW_STEM;
    if (position == 0.0 || width_units == M_GHOST_BOTTOM
        || (whole < 2.0 * M_DEVICE_PER_PIXEL && low)) {
        return M_RoundPixel(centre - half) + half;
    }
    if (width_units == M_GHOST_TOP) {
        return M_RoundPixel(centre + half) - half;
    }
    const bool odd = (int64_t)(whole / M_DEVICE_PER_PIXEL) % 2 != 0;
    const double base = odd ? M_FloorPixel(centre) + 2.0 : M_RoundPixel(centre);
    const double edge = low ? base - half : base + half;
    return base + (M_RoundPixel(edge) - edge);
}

// Finds the blue zone of a horizontal stem from lo to hi: the first one
// whose side holds the stem's edge on that side, first exactly, then
// within BlueFuzz. A ghost stem has only the edge of its own side.
static const TEXT_CFF_TABLE_ZONE *M_FindZone(
    const TEXT_CFF_TABLE_PRIVATE *const private_dict, const double lo,
    const double hi, const double width_units)
{
    for (int32_t pass = 0; pass < 2; pass++) {
        const double fuzz = pass == 0 ? 0.0 : private_dict->blue_fuzz;
        for (int32_t i = 0; i < private_dict->zone_count; i++) {
            const TEXT_CFF_TABLE_ZONE *const zone = &private_dict->zones[i];
            const double ghost = zone->lower ? M_GHOST_TOP : M_GHOST_BOTTOM;
            const double edge = zone->lower ? lo : hi;
            if (width_units != ghost && edge >= zone->bottom - fuzz
                && edge <= zone->top + fuzz) {
                return zone;
            }
        }
    }
    return nullptr;
}

// Gives the device position that the edge on the zone's side of a stem
// from lo to hi moves to. Below the size where BlueScale stops
// suppressing overshoots, an edge in a top zone moves to the zone's top.
// Otherwise it moves to the zone's flat edge, and past it by the
// overshoot in whole pixels, of which BlueScale takes off up to two
// device units once the overshoot reaches BlueShift font units.
static double M_FitToZone(
    const TEXT_CFF_TABLE_PRIVATE *const private_dict,
    const TEXT_CFF_TABLE_ZONE *const zone, const double lo, const double hi,
    const double scale)
{
    const double fuzz = private_dict->blue_fuzz;
    const double blue_scale = private_dict->blue_scale;
    double target;
    double overshoot;
    if (zone->lower) {
        target = M_RoundPixel(zone->top * scale);
        const double edge = fabs(lo - zone->top) <= fuzz ? zone->top : lo;
        overshoot = zone->top - edge;
    } else {
        const double limit =
            M_RoundDevice(blue_scale * M_DEVICE_PER_PIXEL * zone->top);
        if (limit > M_RoundDevice(zone->bottom * scale)) {
            return M_RoundPixel(zone->top * scale);
        }
        target = M_RoundPixel(zone->bottom * scale);
        const double edge = fabs(hi - zone->bottom) <= fuzz ? zone->bottom : hi;
        overshoot = edge - zone->bottom;
    }
    if (overshoot == 0.0) {
        return target;
    }
    double shift = overshoot * scale;
    if (overshoot >= private_dict->blue_shift) {
        const double pull = overshoot * M_DEVICE_PER_PIXEL * blue_scale - 0.5;
        shift -= CLAMP(pull, -M_OVERSHOOT_PULL, M_OVERSHOOT_PULL);
    }
    shift = M_RoundPixel(shift);
    return zone->lower ? target - shift : target + shift;
}

static double M_StemMiddle(const M_FITTED *const stem)
{
    return (stem->lo + stem->hi) / 2.0;
}

static double M_FittedMiddle(const M_FITTED *const stem)
{
    return (stem->fitted_lo + stem->fitted_hi) / 2.0;
}

// Puts stem, whose middle is middle, in the place of the stem at i of
// the same fitted middle, whose middle is other, unless that one lies in
// a blue zone and stem does not, or both or neither do and stem's middle
// is not above.
static void M_ReplaceStem(
    M_AXIS *const axis, const int32_t i, const M_FITTED *const stem,
    const double middle, const double other)
{
    const bool in_zone = axis->stems[i].in_zone;
    if ((in_zone && !stem->in_zone)
        || (in_zone == stem->in_zone && middle <= other)) {
        return;
    }
    axis->stems[i] = *stem;
}

// Adds stem to axis by its middle. Drops a stem whose middle equals one
// in axis, or whose fitted middle lies out of order with its
// neighbours'; one whose fitted middle equals a neighbour's may replace
// it.
static void M_AddStem(M_AXIS *const axis, const M_FITTED *const stem)
{
    const double middle = M_StemMiddle(stem);
    const double fitted = M_FittedMiddle(stem);
    int32_t at = 0;
    while (at < axis->count && middle > M_StemMiddle(&axis->stems[at])) {
        at++;
    }
    if (at < axis->count) {
        const M_FITTED *const next = &axis->stems[at];
        const double next_fitted = M_FittedMiddle(next);
        if (middle == M_StemMiddle(next) || fitted > next_fitted) {
            return;
        }
        if (fitted == next_fitted) {
            M_ReplaceStem(axis, at, stem, middle, M_StemMiddle(next));
            return;
        }
    }
    if (at > 0) {
        const M_FITTED *const last = &axis->stems[at - 1];
        const double last_fitted = M_FittedMiddle(last);
        if (fitted < last_fitted) {
            return;
        }
        if (fitted == last_fitted) {
            M_ReplaceStem(axis, at - 1, stem, middle, M_StemMiddle(last));
            return;
        }
    }
    memmove(
        &axis->stems[at + 1], &axis->stems[at],
        sizeof(M_FITTED) * (size_t)(axis->count - at));
    axis->stems[at] = *stem;
    axis->count++;
}

// Moves edge onto the edge of pair that lies within M_MERGE_DISTANCE,
// unless it has merged before, the second edge winning. Returns true
// when the other edge of the stem has merged too, which ends merging.
static bool M_MergeEdge(
    double *const edge, bool *const merged, const bool other_merged,
    const double *const pair)
{
    if (*merged) {
        return false;
    }
    for (int32_t i = 0; i < 2; i++) {
        if (fabs(*edge - pair[i]) < M_MERGE_DISTANCE) {
            *edge = pair[i];
            *merged = true;
            if (other_merged) {
                return true;
            }
        }
    }
    return false;
}

// Moves the edges a and b of a stem onto the edges of the stems merged
// before it, then records them.
static void M_MergeEdges(M_AXIS *const axis, double *const a, double *const b)
{
    bool merged_a = false;
    bool merged_b = false;
    for (int32_t i = 0; i < axis->merged_count; i += 2) {
        const double *const pair = &axis->merged[i];
        if (M_MergeEdge(a, &merged_a, merged_b, pair)
            || M_MergeEdge(b, &merged_b, merged_a, pair)) {
            break;
        }
    }
    axis->merged[axis->merged_count++] = *a;
    axis->merged[axis->merged_count++] = *b;
}

// Fits a horizontal stem from lo to hi to zone, adding it to axis.
static void M_FitToZoneStem(
    const TEXT_CFF_TABLE_PRIVATE *const private_dict,
    const TEXT_CFF_TABLE_ZONE *const zone, const M_STEM *const stem,
    const double lo, const double hi, const double snapped, const double scale,
    M_AXIS *const axis)
{
    const double target = M_FitToZone(private_dict, zone, lo, hi, scale);
    const double width_units = stem->b - stem->a;
    if (width_units == M_GHOST_BOTTOM || width_units == M_GHOST_TOP) {
        const double edge = zone->lower ? lo : hi;
        const double inset = zone->lower ? M_GHOST_INSET : -M_GHOST_INSET;
        const double fitted = (target + inset) / scale;
        M_AddStem(axis, &(M_FITTED) { edge, fitted, edge, fitted, true });
        return;
    }
    const double whole = M_RoundDevice(snapped);
    const double edge_centre =
        zone->lower ? target + whole / 2.0 : target - whole / 2.0;
    const double centre =
        M_RoundCentre(edge_centre, snapped, stem->a, width_units) / scale;
    const double half =
        M_HalfWidth((hi - lo) / 2.0, (hi - lo) * scale, snapped, scale);
    M_AddStem(axis, &(M_FITTED) { lo, centre - half, hi, centre + half, true });
}

// Fits a stem and adds it to axis, the fitted stems of its axis.
static void M_FitStem(
    const TEXT_CFF_TABLE_PRIVATE *const private_dict, const M_STEM *const stem,
    const double scale, M_AXIS *const axis)
{
    const double width_units = stem->b - stem->a;
    if (fabs(width_units) < M_MIN_STEM_WIDTH) {
        return;
    }
    double a = stem->a;
    double b = stem->b;
    M_MergeEdges(axis, &a, &b);
    const double lo = fmin(a, b);
    const double hi = fmax(a, b);
    const double width = hi - lo;
    const double device = width * scale;
    const TEXT_CFF_TABLE_WIDTHS *const widths =
        &private_dict->widths[stem->vertical];
    const double snapped = M_SnapWidth(widths, width, device, scale);
    if (!stem->vertical) {
        const TEXT_CFF_TABLE_ZONE *const zone =
            M_FindZone(private_dict, lo, hi, width_units);
        if (zone != nullptr) {
            M_FitToZoneStem(
                private_dict, zone, stem, lo, hi, snapped, scale, axis);
            return;
        }
        if (width_units == M_GHOST_BOTTOM || width_units == M_GHOST_TOP) {
            const bool bottom = width_units == M_GHOST_BOTTOM;
            const double edge = bottom ? lo : hi;
            const double inset = bottom ? M_GHOST_INSET : -M_GHOST_INSET;
            const double fitted = (M_RoundDevice(edge * scale) + inset) / scale;
            M_AddStem(axis, &(M_FITTED) { edge, fitted, edge, fitted, false });
            return;
        }
    }
    const double middle = (lo + width / 2.0) * scale;
    const double centre =
        M_RoundCentre(middle, snapped, stem->a, width_units) / scale;
    const double half = M_HalfWidth(width / 2.0, device, snapped, scale);
    M_AddStem(
        axis, &(M_FITTED) { lo, centre - half, hi, centre + half, false });
}

// Builds the map of the fitted stems of axis. Two edges out of order both
// move to their average, and each fitted position moves by half the
// distance; a fitted position below the one before it moves up to it.
// Between such edges the map stays flat.
static void M_BuildMap(
    const M_AXIS *const axis, const double scale, M_MAP *const map)
{
    const int32_t count = 2 * axis->count;
    double *const edges = map->edges;
    double fitted[2 * M_MAX_STEMS] = {};
    for (int32_t i = 0; i < axis->count; i++) {
        const M_FITTED *const stem = &axis->stems[i];
        edges[2 * i] = stem->lo;
        edges[2 * i + 1] = stem->hi;
        fitted[2 * i] = stem->fitted_lo;
        fitted[2 * i + 1] = stem->fitted_hi;
    }
    map->count = count;
    if (count == 0) {
        return;
    }
    map->slopes[0] = scale;
    map->offsets[0] = (fitted[0] - edges[0]) * scale;
    for (int32_t i = 0; i + 1 < count; i++) {
        const double distance = edges[i + 1] - edges[i];
        double slope = 0.0;
        if (distance <= 0.0) {
            const double average = (edges[i + 1] + edges[i]) / 2.0;
            fitted[i] += distance / 2.0;
            fitted[i + 1] -= distance / 2.0;
            edges[i] = average;
            edges[i + 1] = average;
        } else if (fitted[i + 1] <= fitted[i]) {
            fitted[i + 1] = fitted[i];
        } else {
            const double rise = scale * (fitted[i + 1] - fitted[i]);
            slope = fmin(rise / distance, M_MAX_SLOPE);
        }
        map->slopes[i + 1] = slope;
        map->offsets[i + 1] = fitted[i] * scale - edges[i] * slope;
    }
    map->slopes[count] = scale;
    map->offsets[count] = (fitted[count - 1] - edges[count - 1]) * scale;
}

// Gives the device position of value, in font units, under map.
static double M_MapValue(
    const M_MAP *const map, const double value, const double scale)
{
    if (map->count == 0) {
        return value * scale;
    }
    int32_t i = 0;
    while (i < map->count && map->edges[i] <= value) {
        i++;
    }
    return map->slopes[i] * value + map->offsets[i];
}

// Gives whether mask holds the stem i: all stems without a mask.
static bool M_InMask(
    const M_GLYPH *const glyph, const int32_t mask, const int32_t i)
{
    return mask < 0 || (glyph->masks[mask][i / 8] & (0x80 >> (i % 8))) != 0;
}

static void M_BuildMaps(
    const M_GLYPH *const glyph, const int32_t mask, const double scale,
    M_MASK_MAPS *const maps)
{
    M_AXIS *const axes = Mem_AllocArrZ(2, sizeof(M_AXIS));
    for (int32_t i = 0; i < glyph->stem_count; i++) {
        const M_STEM *const stem = &glyph->stems[i];
        if (M_InMask(glyph, mask, i)) {
            M_FitStem(glyph->private_dict, stem, scale, &axes[stem->vertical]);
        }
    }
    M_BuildMap(&axes[1], scale, &maps->x);
    M_BuildMap(&axes[0], scale, &maps->y);
    maps->built = true;
    Mem_Free(axes);
}

static void M_AddOutlinePoint(
    void *const user, const TEXT_CFF_FLATTEN_POINT point)
{
    M_DRAWING *const drawing = user;
    TEXT_CFF_HINTS_OUTLINE *const outline = drawing->outline;
    if (outline->point_count == drawing->point_capacity) {
        drawing->point_capacity =
            drawing->point_capacity != 0 ? drawing->point_capacity * 2 : 64;
        outline->points = Mem_ReallocArr(
            outline->points, (size_t)drawing->point_capacity,
            sizeof(TEXT_CFF_HINTS_POINT));
    }
    const double pixel = 65536.0 * M_DEVICE_PER_PIXEL;
    outline->points[outline->point_count++] =
        (TEXT_CFF_HINTS_POINT) { point.x / pixel, point.y / pixel };
    drawing->pen = point;
}

// Ends the contour drawn last, or drops it when it has a single point.
static void M_EndContour(M_DRAWING *const drawing)
{
    TEXT_CFF_HINTS_OUTLINE *const outline = drawing->outline;
    const int32_t start = outline->contour_count > 0
        ? outline->ends[outline->contour_count - 1]
        : 0;
    if (outline->point_count - start < 2) {
        outline->point_count = start;
        return;
    }
    if (outline->contour_count == drawing->contour_capacity) {
        drawing->contour_capacity =
            drawing->contour_capacity != 0 ? drawing->contour_capacity * 2 : 8;
        outline->ends = Mem_ReallocArr(
            outline->ends, (size_t)drawing->contour_capacity, sizeof(int32_t));
    }
    outline->ends[outline->contour_count++] = outline->point_count;
}

// Gives the 1/65536 device unit at or below the device position of the
// point, under its hint mask's maps.
static TEXT_CFF_FLATTEN_POINT M_MapPoint(
    const M_GLYPH *const glyph, const M_POINT *const point,
    M_MASK_MAPS *const maps, const double scale)
{
    M_MASK_MAPS *const mask_maps = &maps[point->mask + 1];
    if (!mask_maps->built) {
        M_BuildMaps(glyph, point->mask, scale, mask_maps);
    }
    const double x = M_MapValue(&mask_maps->x, point->x, scale);
    const double y = M_MapValue(&mask_maps->y, point->y, scale);
    return (TEXT_CFF_FLATTEN_POINT) {
        (int32_t)floor(x * 65536.0),
        (int32_t)floor(y * 65536.0),
    };
}

static void M_DrawGlyph(
    const M_GLYPH *const glyph, const double scale, const int32_t flatness,
    TEXT_CFF_HINTS_OUTLINE *const outline)
{
    M_MASK_MAPS *const maps =
        Mem_AllocArrZ((size_t)glyph->mask_count + 1, sizeof(M_MASK_MAPS));
    M_DRAWING drawing = { .outline = outline };
    for (int32_t i = 0; i < glyph->point_count; i++) {
        const M_POINT *const point = &glyph->points[i];
        const TEXT_CFF_FLATTEN_POINT at = M_MapPoint(glyph, point, maps, scale);
        if (point->kind == M_POINT_MOVE) {
            M_EndContour(&drawing);
        }
        if (point->kind != M_POINT_CURVE || i + 2 >= glyph->point_count) {
            M_AddOutlinePoint(&drawing, at);
            continue;
        }
        const TEXT_CFF_FLATTEN_POINT control =
            M_MapPoint(glyph, &glyph->points[i + 1], maps, scale);
        const TEXT_CFF_FLATTEN_POINT end =
            M_MapPoint(glyph, &glyph->points[i + 2], maps, scale);
        const int32_t x[4] = { drawing.pen.x, at.x, control.x, end.x };
        const int32_t y[4] = { drawing.pen.y, at.y, control.y, end.y };
        TextCffFlatten_Cubic(x, y, flatness, M_AddOutlinePoint, &drawing);
        i += 2;
    }
    M_EndContour(&drawing);
    Mem_Free(maps);
}

RESULT TextCffHints_Load(
    const uint8_t *const cff, const size_t size, TEXT_CFF_HINTS **const out)
{
    *out = nullptr;
    TEXT_CFF_TABLE *table = nullptr;
    MUST(TextCffTable_Load(cff, size, &table));
    *out = Mem_AllocZ(sizeof(**out));
    (*out)->table = table;
    return OK;
}

RESULT TextCffHints_Fit(
    const TEXT_CFF_HINTS *const hints, const uint32_t glyph, const int32_t ppem,
    const int32_t units_per_em, TEXT_CFF_HINTS_OUTLINE *const out)
{
    *out = (TEXT_CFF_HINTS_OUTLINE) {};
    FAIL_IF(ppem <= 0 || units_per_em <= 0, "Invalid CFF fitting size");
    const uint8_t *code = nullptr;
    size_t length = 0;
    MUST(TextCffTable_GetCharstring(hints->table, glyph, &code, &length));
    M_GLYPH *const state = Mem_AllocZ(sizeof(*state));
    state->table = hints->table;
    state->glyph = glyph;
    state->mask = -1;
    RESULT result =
        TextCffTable_GetPrivate(hints->table, glyph, &state->private_dict);
    if (IS_OK(result)) {
        result = M_Run(state, code, length, 0);
    }
    if (IS_OK(result) && !state->unsupported) {
        // The rasterizer scales by a pixel scale in 16.16 fixed point.
        const double pixel_scale =
            floor(65536.0 * ppem / units_per_em + 0.5) / 65536.0;
        const double scale = M_DEVICE_PER_PIXEL * pixel_scale;
        M_DrawGlyph(state, scale, TextCffFlatten_GetFlatness(ppem), out);
    }
    Mem_Free(state->points);
    Mem_Free(state->masks);
    Mem_Free(state);
    return Result_Prefix(result, "Cannot fit CFF glyph %u", glyph);
}

void TextCffHints_FreeOutline(TEXT_CFF_HINTS_OUTLINE *const outline)
{
    Mem_Free(outline->points);
    Mem_Free(outline->ends);
    *outline = (TEXT_CFF_HINTS_OUTLINE) {};
}

void TextCffHints_Free(TEXT_CFF_HINTS *const hints)
{
    if (hints != nullptr) {
        TextCffTable_Free(hints->table);
        Mem_Free(hints);
    }
}
