#include "tests/test.h"

#include "core/text/cff_scan.h"

// Samples the rectangle x0..x1, y0..y1 (pixels, y upward) in the 2 x 2
// pixels below and right of 0, 2.
static void M_Count(
    const double x0, const double y0, const double x1, const double y1,
    uint8_t counts[4])
{
    TEXT_CFF_HINTS_POINT points[4] = {
        { x0, y0 },
        { x1, y0 },
        { x1, y1 },
        { x0, y1 },
    };
    int32_t ends[1] = { 4 };
    const TEXT_CFF_HINTS_OUTLINE outline = {
        .points = points,
        .point_count = 4,
        .ends = ends,
        .contour_count = 1,
    };
    const TEXT_CFF_SCAN_BOX box = { 0, 2, 2, 2 };
    TextCffScan_Count(&outline, 0.0, box, counts);
}

TEST(a_whole_pixel_covers_all_16_centres)
{
    uint8_t counts[4];
    M_Count(0.0, 1.0, 1.0, 2.0, counts);
    CHECK_EQ_INT(counts[0], 16);
    CHECK_EQ_INT(counts[1], 0);
    CHECK_EQ_INT(counts[2], 0);
}

TEST(a_tall_sliver_between_centres_keeps_one_per_row)
{
    uint8_t counts[4];
    M_Count(0.30, 0.5, 0.36, 1.5, counts);
    CHECK_EQ_INT(counts[0], 2);
    CHECK_EQ_INT(counts[1], 0);
    CHECK_EQ_INT(counts[2], 2);
    CHECK_EQ_INT(counts[3], 0);
}

TEST(a_flat_sliver_between_centres_keeps_one_per_column)
{
    uint8_t counts[4];
    M_Count(0.0, 1.0, 1.0, 1.06, counts);
    CHECK_EQ_INT(counts[0], 4);
    CHECK_EQ_INT(counts[1], 0);
    CHECK_EQ_INT(counts[2], 0);
}
