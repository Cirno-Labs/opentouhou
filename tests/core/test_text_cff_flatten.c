#include "tests/test.h"

#include "core/text/cff_flatten.h"

#define M_MAX_LINES 64

typedef struct {
    TEXT_CFF_FLATTEN_POINT ends[M_MAX_LINES];
    int32_t count;
} M_LINES;

static void M_LineTo(void *const user, const TEXT_CFF_FLATTEN_POINT to)
{
    M_LINES *const lines = user;
    CHECK(lines->count < M_MAX_LINES);
    lines->ends[lines->count++] = to;
}

static M_LINES M_Flatten(const int32_t x[4], const int32_t y[4])
{
    M_LINES lines = {};
    TextCffFlatten_Cubic(
        x, y, TextCffFlatten_GetFlatness(40), M_LineTo, &lines);
    return lines;
}

TEST(a_straight_evenly_spaced_cubic_is_one_line)
{
    const int32_t x[4] = { 0, 0x10000, 0x20000, 0x30001 };
    const int32_t y[4] = { 5, 5, 5, 5 };
    const M_LINES lines = M_Flatten(x, y);
    CHECK_EQ_INT(lines.count, 1);
    CHECK_EQ_INT(lines.ends[0].x, 0x30001);
    CHECK_EQ_INT(lines.ends[0].y, 5);
}

TEST(a_curve_splits_into_at_most_32_lines_that_end_on_its_end)
{
    const int32_t x[4] = { 0, 0, 0x2a0000, 0x400000 };
    const int32_t y[4] = { 0, 0x2a0000, 0x400000, 0x400003 };
    const M_LINES lines = M_Flatten(x, y);
    CHECK(lines.count > 1 && lines.count <= 32);
    CHECK_EQ_INT(lines.ends[lines.count - 1].x, 0x400000);
    CHECK_EQ_INT(lines.ends[lines.count - 1].y, 0x400003);
    for (int32_t i = 1; i < lines.count; i++) {
        CHECK(lines.ends[i].x >= lines.ends[i - 1].x);
        CHECK(lines.ends[i].y >= lines.ends[i - 1].y);
    }
}

TEST(a_curve_127_device_units_wide_splits_in_halves_first)
{
    const int32_t x[4] = { 0, 0x400000, 0x800000, 0xc00000 };
    const int32_t y[4] = { 0, 0, 0, 0 };
    const M_LINES lines = M_Flatten(x, y);
    CHECK_EQ_INT(lines.count, 2);
    CHECK_EQ_INT(lines.ends[0].x, 0x600000);
    CHECK_EQ_INT(lines.ends[1].x, 0xc00000);
}

TEST(flatness_follows_the_lines_per_em)
{
    CHECK_EQ_INT(TextCffFlatten_GetFlatness(2), 0x9000);
    CHECK_EQ_INT(TextCffFlatten_GetFlatness(10), 152332);
    CHECK_EQ_INT(TextCffFlatten_GetFlatness(13), 0x19000);
    CHECK_EQ_INT(TextCffFlatten_GetFlatness(40), 0x19000);
}
