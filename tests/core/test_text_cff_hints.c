#include "tests/test.h"

#include "core/text/cff_hints.h"

#include <math.h>
#include <string.h>

// The glyphs of the table that M_BuildTable builds, at 10 pixels per em of
// 1000 units: 1 pixel is about 100 units, and fitting works in quarter
// pixels of 0.039978 units each.
// - M_GLYPH_MASKS: a vertical stem from 400 to 550, which the first
//   contour's hint mask holds and the second's does not.
// - M_GLYPH_LOW: a vertical stem from 100 to 180.
// - M_GLYPH_ZONE: a horizontal stem from 450 to 505, in the top zone from
//   500 to 510.
// - M_GLYPH_SUBRS: the first contour of M_GLYPH_MASKS, its stem from a
//   local subroutine and its lines from a global one.
// - M_GLYPH_WIDTH: M_GLYPH_SUBRS without subroutines, after a width.
// - M_GLYPH_CURVE: a curve from 0, 0 to 100, 100.
// - M_GLYPH_OVERSHOOT: a horizontal stem from -8 to 52, in the bottom
//   zone from -10 to 0, 8 units past its flat edge.
// - M_GLYPH_STANDARD: a horizontal stem from 300 to 375, near StdHW 80.
// - M_GLYPH_SEAC: an accented glyph composed of two others.
// - M_GLYPH_CUT: a charstring cut inside a number.
enum {
    M_GLYPH_NOTDEF,
    M_GLYPH_MASKS,
    M_GLYPH_LOW,
    M_GLYPH_ZONE,
    M_GLYPH_SUBRS,
    M_GLYPH_WIDTH,
    M_GLYPH_CURVE,
    M_GLYPH_OVERSHOOT,
    M_GLYPH_STANDARD,
    M_GLYPH_SEAC,
    M_GLYPH_CUT,
    M_GLYPH_COUNT,
};

#define M_PPEM 10
#define M_UNITS_PER_EM 1000
#define M_MAX_TABLE 1024
#define M_MAX_CODE 64

// Type 2 operators, and the number of the first subroutine of a short
// list: subroutine numbers count from -107.
#define M_HSTEM 1
#define M_VSTEM 3
#define M_RLINETO 5
#define M_RRCURVETO 8
#define M_CALLSUBR 10
#define M_RETURN 11
#define M_ENDCHAR 14
#define M_HINTMASK 19
#define M_RMOVETO 21
#define M_CALLGSUBR 29
#define M_FIRST_SUBR (-107)

typedef struct {
    uint8_t bytes[M_MAX_CODE];
    size_t size;
} M_CODE;

typedef struct {
    uint8_t bytes[M_MAX_TABLE];
    size_t size;
} M_TABLE;

// Appends the charstring numbers and operators of items: a value of 1000
// or more is the operator value - 1000, any other a number.
#define M_OP(op_) (1000 + (op_))
static M_CODE M_Charstring(const int32_t *const items, const size_t count)
{
    M_CODE code = {};
    for (size_t i = 0; i < count; i++) {
        const int32_t item = items[i];
        if (item >= 1000) {
            code.bytes[code.size++] = (uint8_t)(item - 1000);
        } else {
            code.bytes[code.size++] = 28;
            code.bytes[code.size++] = (uint8_t)((uint16_t)item >> 8);
            code.bytes[code.size++] = (uint8_t)item;
        }
    }
    return code;
}
#define M_CHARSTRING(...)                                                      \
    M_Charstring(                                                              \
        (const int32_t[]) { __VA_ARGS__ },                                     \
        sizeof((const int32_t[]) { __VA_ARGS__ }) / sizeof(int32_t))

static void M_Put(M_TABLE *const table, const uint32_t value, const int bytes)
{
    for (int i = bytes - 1; i >= 0; i--) {
        table->bytes[table->size++] = (uint8_t)(value >> (8 * i));
    }
}

// Appends a DICT integer of 5 bytes, whose size does not depend on value.
static size_t M_PutDictInt(M_TABLE *const table, const int32_t value)
{
    const size_t at = table->size;
    M_Put(table, 29, 1);
    M_Put(table, (uint32_t)value, 4);
    return at;
}

static void M_PatchDictInt(
    M_TABLE *const table, const size_t at, const int32_t value)
{
    const size_t size = table->size;
    table->size = at;
    M_PutDictInt(table, value);
    table->size = size;
}

// Appends an INDEX of 2-byte offsets.
static void M_PutIndex(
    M_TABLE *const table, const M_CODE *const items, const int32_t count)
{
    M_Put(table, (uint32_t)count, 2);
    if (count == 0) {
        return;
    }
    M_Put(table, 2, 1);
    uint32_t offset = 1;
    M_Put(table, offset, 2);
    for (int32_t i = 0; i < count; i++) {
        offset += (uint32_t)items[i].size;
        M_Put(table, offset, 2);
    }
    for (int32_t i = 0; i < count; i++) {
        memcpy(table->bytes + table->size, items[i].bytes, items[i].size);
        table->size += items[i].size;
    }
}

static M_TABLE M_BuildTable(void)
{
    M_TABLE table = {};
    M_Put(&table, 0x01000404, 4);
    const M_CODE name = { { 'A' }, 1 };
    M_PutIndex(&table, &name, 1);
    // The Top DICT: the offsets of the charstrings and the Private DICT,
    // patched once they are known.
    M_Put(&table, 0x00010101, 4);
    M_Put(&table, 18, 1);
    const size_t charstrings = M_PutDictInt(&table, 0);
    M_Put(&table, 17, 1);
    const size_t private_size = M_PutDictInt(&table, 0);
    const size_t private_at = M_PutDictInt(&table, 0);
    M_Put(&table, 18, 1);
    M_PutIndex(&table, nullptr, 0);
    const M_CODE global_subr = M_CHARSTRING(
        400, 0, M_OP(M_RMOVETO), 150, 0, M_OP(M_RLINETO), M_OP(M_RETURN));
    M_PutIndex(&table, &global_subr, 1);
    M_PatchDictInt(&table, charstrings, (int32_t)table.size);
    const M_CODE glyphs[M_GLYPH_COUNT] = {
        [M_GLYPH_NOTDEF] = M_CHARSTRING(M_OP(M_ENDCHAR)),
        [M_GLYPH_MASKS] = M_CHARSTRING(
            400, 150, M_OP(M_VSTEM), M_OP(M_HINTMASK), M_OP(0x80), 400, 0,
            M_OP(M_RMOVETO), 150, 0, M_OP(M_RLINETO), 0, 100, M_OP(M_RLINETO),
            -150, 0, M_OP(M_RLINETO), M_OP(M_HINTMASK), M_OP(0x00), 0, 100,
            M_OP(M_RMOVETO), 150, 0, M_OP(M_RLINETO), M_OP(M_ENDCHAR)),
        [M_GLYPH_LOW] = M_CHARSTRING(
            100, 80, M_OP(M_VSTEM), 100, 0, M_OP(M_RMOVETO), 80, 0,
            M_OP(M_RLINETO), M_OP(M_ENDCHAR)),
        [M_GLYPH_ZONE] = M_CHARSTRING(
            450, 55, M_OP(M_HSTEM), 0, 450, M_OP(M_RMOVETO), 0, 55,
            M_OP(M_RLINETO), M_OP(M_ENDCHAR)),
        [M_GLYPH_SUBRS] = M_CHARSTRING(
            M_FIRST_SUBR, M_OP(M_CALLSUBR), M_FIRST_SUBR, M_OP(M_CALLGSUBR),
            M_OP(M_ENDCHAR)),
        [M_GLYPH_WIDTH] = M_CHARSTRING(
            500, 400, 150, M_OP(M_VSTEM), 400, 0, M_OP(M_RMOVETO), 150, 0,
            M_OP(M_RLINETO), M_OP(M_ENDCHAR)),
        [M_GLYPH_CURVE] = M_CHARSTRING(
            0, 0, M_OP(M_RMOVETO), 0, 55, 45, 45, 55, 0, M_OP(M_RRCURVETO),
            M_OP(M_ENDCHAR)),
        [M_GLYPH_OVERSHOOT] = M_CHARSTRING(
            -8, 60, M_OP(M_HSTEM), 0, -8, M_OP(M_RMOVETO), 0, 60,
            M_OP(M_RLINETO), M_OP(M_ENDCHAR)),
        [M_GLYPH_STANDARD] = M_CHARSTRING(
            300, 75, M_OP(M_HSTEM), 0, 300, M_OP(M_RMOVETO), 0, 75,
            M_OP(M_RLINETO), M_OP(M_ENDCHAR)),
        [M_GLYPH_SEAC] = M_CHARSTRING(0, 0, 0, 65, 97, M_OP(M_ENDCHAR)),
        [M_GLYPH_CUT] = { { 28, 1 }, 2 },
    };
    M_PutIndex(&table, glyphs, M_GLYPH_COUNT);
    // The Private DICT: BlueValues -10 0 500 510, StdHW 80 and the local
    // subroutines after it.
    const size_t private_start = table.size;
    M_PatchDictInt(&table, private_at, (int32_t)private_start);
    const int32_t blues[] = { -10, 10, 490, 10 };
    for (size_t i = 0; i < 4; i++) {
        M_PutDictInt(&table, blues[i]);
    }
    M_Put(&table, 6, 1);
    M_PutDictInt(&table, 80);
    M_Put(&table, 10, 1);
    const size_t subrs = M_PutDictInt(&table, 0);
    M_Put(&table, 19, 1);
    const int32_t size = (int32_t)(table.size - private_start);
    M_PatchDictInt(&table, private_size, size);
    M_PatchDictInt(&table, subrs, size);
    const M_CODE local_subr =
        M_CHARSTRING(400, 150, M_OP(M_VSTEM), M_OP(M_RETURN));
    M_PutIndex(&table, &local_subr, 1);
    return table;
}

static TEXT_CFF_HINTS *M_Load(void)
{
    const M_TABLE table = M_BuildTable();
    TEXT_CFF_HINTS *hints = nullptr;
    CHECK(IS_OK(TextCffHints_Load(table.bytes, table.size, &hints)));
    CHECK(hints != nullptr);
    return hints;
}

// Draws glyph at ppem pixels per em into out.
static RESULT M_Fit(
    const uint32_t glyph, const int32_t ppem, TEXT_CFF_HINTS_OUTLINE *const out)
{
    TEXT_CFF_HINTS *const hints = M_Load();
    const RESULT result =
        TextCffHints_Fit(hints, glyph, ppem, M_UNITS_PER_EM, out);
    TextCffHints_Free(hints);
    return result;
}

static void M_CheckNear(const double actual, const double expected)
{
    if (fabs(actual - expected) > 0.001) {
        TEST_FAIL("Fitted to %.4f, expected %.4f", actual, expected);
    }
}

TEST(points_follow_the_stems_of_their_hint_mask)
{
    // The stem is 1.5 pixels wide: its centre goes to a pixel's edge and
    // its unnarrowed upper edge onto the grid, at 5 pixels, then it
    // narrows to 1.47 pixels. Without the stem, x scales as it is.
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_MASKS, M_PPEM, &outline)));
    CHECK_EQ_INT(outline.contour_count, 2);
    CHECK_EQ_INT(outline.point_count, 6);
    CHECK_EQ_INT(outline.ends[0], 4);
    const TEXT_CFF_HINTS_POINT *const p = outline.points;
    M_CheckNear(p[0].x, 3.5160);
    M_CheckNear(p[1].x, 4.9848);
    M_CheckNear(p[3].x, 3.5160);
    M_CheckNear(p[2].y, 0.9995);
    M_CheckNear(p[4].x, 3.9978);
    M_CheckNear(p[5].x, 5.4970);
    M_CheckNear(p[5].y, 1.9989);
    TextCffHints_FreeOutline(&outline);
}

TEST(a_stem_below_200_units_puts_its_lower_edge_on_the_grid)
{
    // 0.8 pixels wide: the unnarrowed lower edge goes to 1 pixel, then
    // the stem narrows to 0.72 pixels about its centre.
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_LOW, M_PPEM, &outline)));
    CHECK_EQ_INT(outline.point_count, 2);
    M_CheckNear(outline.points[0].x, 1.0404);
    M_CheckNear(outline.points[1].x, 1.7592);
    TextCffHints_FreeOutline(&outline);
}

TEST(a_top_zone_edge_goes_to_the_zone_top_at_small_sizes)
{
    // The stem's upper edge goes to 510 units rounded, 5 pixels, less
    // half the narrowing of its rounded width.
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_ZONE, M_PPEM, &outline)));
    CHECK_EQ_INT(outline.point_count, 2);
    M_CheckNear(outline.points[0].y, 4.4908);
    M_CheckNear(outline.points[1].y, 4.9595);
    M_CheckNear(outline.points[0].x, 0.0);
    TextCffHints_FreeOutline(&outline);
}

TEST(blue_scale_takes_off_an_overshoot_of_blue_shift_units)
{
    // At 75 pixels per em the 8 units of overshoot are 2.4 quarter
    // pixels, less 0.77 for BlueScale, which rounds to no overshoot: the
    // stem's lower edge stays on the zone's flat edge at 0.
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_OVERSHOOT, 75, &outline)));
    CHECK_EQ_INT(outline.point_count, 2);
    M_CheckNear(outline.points[0].y, 0.0155);
    M_CheckNear(outline.points[1].y, 4.4843);
    TextCffHints_FreeOutline(&outline);
}

TEST(a_stem_near_std_hw_takes_its_width_without_stem_snap_h)
{
    // 75 units are 2.998 quarter pixels, 0.2 short of StdHW's 3.198: the
    // stem takes that width, which moves its rounded centre down by 0.1
    // quarter pixel, then narrows to 2.875 quarter pixels.
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_STANDARD, M_PPEM, &outline)));
    CHECK_EQ_INT(outline.point_count, 2);
    M_CheckNear(outline.points[0].y, 3.2409);
    M_CheckNear(outline.points[1].y, 3.9596);
    TextCffHints_FreeOutline(&outline);
}

TEST(a_curve_becomes_lines_that_end_on_its_end_point)
{
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_CURVE, M_PPEM, &outline)));
    CHECK_EQ_INT(outline.contour_count, 1);
    CHECK(outline.point_count > 3);
    const TEXT_CFF_HINTS_POINT end = outline.points[outline.point_count - 1];
    CHECK(end.x == 0.99945068359375 && end.y == 0.99945068359375);
    for (int32_t i = 1; i < outline.point_count; i++) {
        CHECK(outline.points[i].x >= outline.points[i - 1].x);
        CHECK(outline.points[i].y >= outline.points[i - 1].y);
    }
    TextCffHints_FreeOutline(&outline);
}

TEST(subroutines_and_a_width_read_as_inline_code)
{
    const uint32_t glyphs[] = { M_GLYPH_SUBRS, M_GLYPH_WIDTH };
    for (size_t i = 0; i < 2; i++) {
        TEXT_CFF_HINTS_OUTLINE outline;
        CHECK(IS_OK(M_Fit(glyphs[i], M_PPEM, &outline)));
        CHECK_EQ_INT(outline.point_count, 2);
        M_CheckNear(outline.points[0].x, 3.5160);
        M_CheckNear(outline.points[1].x, 4.9848);
        TextCffHints_FreeOutline(&outline);
    }
}

TEST(a_composed_glyph_draws_nothing)
{
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(IS_OK(M_Fit(M_GLYPH_SEAC, M_PPEM, &outline)));
    CHECK_EQ_INT(outline.point_count, 0);
    CHECK(outline.points == nullptr);
}

TEST(a_cut_charstring_or_missing_glyph_fails)
{
    TEXT_CFF_HINTS_OUTLINE outline;
    CHECK(!Result_Ignore(M_Fit(M_GLYPH_CUT, M_PPEM, &outline)));
    CHECK(!Result_Ignore(M_Fit(M_GLYPH_COUNT, M_PPEM, &outline)));
}

TEST(a_cut_or_foreign_table_fails_to_load)
{
    M_TABLE table = M_BuildTable();
    for (size_t size = 0; size < table.size; size++) {
        TEXT_CFF_HINTS *hints = nullptr;
        CHECK(!Result_Ignore(TextCffHints_Load(table.bytes, size, &hints)));
        CHECK(hints == nullptr);
    }
    table.bytes[0] = 2;
    TEXT_CFF_HINTS *hints = nullptr;
    CHECK(!Result_Ignore(TextCffHints_Load(table.bytes, table.size, &hints)));
}
