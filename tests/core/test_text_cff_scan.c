#include "tests/test.h"

#include "core/text/cff_scan.h"

// Samples the rectangle x0..x1, y0..y1 (pixels, y upward) in the columns
// x 2 pixels below and right of 0, 2, smeared widen pixels right.
static void M_Count(
    const double x0, const double y0, const double x1, const double y1,
    const int32_t widen, const int32_t columns, uint8_t *const counts)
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
    const TEXT_CFF_SCAN_BOX box = { 0, 2, columns, 2 };
    TextCffScan_Count(&outline, 0.0, widen, box, counts);
}

TEST(a_whole_pixel_covers_all_16_centres)
{
    uint8_t counts[4];
    M_Count(0.0, 1.0, 1.0, 2.0, 0, 2, counts);
    CHECK_EQ_INT(counts[0], 16);
    CHECK_EQ_INT(counts[1], 0);
    CHECK_EQ_INT(counts[2], 0);
}

TEST(a_tall_sliver_between_centres_keeps_one_per_row)
{
    uint8_t counts[4];
    M_Count(0.30, 0.5, 0.36, 1.5, 0, 2, counts);
    CHECK_EQ_INT(counts[0], 2);
    CHECK_EQ_INT(counts[1], 0);
    CHECK_EQ_INT(counts[2], 2);
    CHECK_EQ_INT(counts[3], 0);
}

TEST(a_flat_sliver_between_centres_keeps_one_per_column)
{
    uint8_t counts[4];
    M_Count(0.0, 1.0, 1.0, 1.06, 0, 2, counts);
    CHECK_EQ_INT(counts[0], 4);
    CHECK_EQ_INT(counts[1], 0);
    CHECK_EQ_INT(counts[2], 0);
}

TEST(bold_smears_the_covered_centres_right)
{
    uint8_t counts[4];
    M_Count(0.0, 1.0, 0.5, 2.0, 1, 2, counts);
    CHECK_EQ_INT(counts[0], 16);
    CHECK_EQ_INT(counts[1], 8);
    CHECK_EQ_INT(counts[2], 0);
}

TEST(wider_bold_smears_whole_pixels_more)
{
    uint8_t counts[10];
    M_Count(0.0, 1.0, 0.5, 2.0, 2, 5, counts);
    CHECK_EQ_INT(counts[1], 16);
    CHECK_EQ_INT(counts[2], 8);
    CHECK_EQ_INT(counts[3], 0);
    M_Count(0.0, 1.0, 0.5, 2.0, 3, 5, counts);
    CHECK_EQ_INT(counts[2], 16);
    CHECK_EQ_INT(counts[3], 8);
    CHECK_EQ_INT(counts[4], 0);
}

TEST(bold_stops_at_the_right_edge_of_the_row)
{
    uint8_t counts[4];
    M_Count(1.5, 1.0, 2.0, 2.0, 3, 2, counts);
    CHECK_EQ_INT(counts[0], 0);
    CHECK_EQ_INT(counts[1], 8);
    CHECK_EQ_INT(counts[2], 0);
    CHECK_EQ_INT(counts[3], 0);
}

TEST(bold_widens_by_a_pixel_more_at_32_76_and_121_pixels)
{
    CHECK_EQ_INT(TextCffScan_BoldWidth(15.0f), 1);
    CHECK_EQ_INT(TextCffScan_BoldWidth(31.0f), 1);
    CHECK_EQ_INT(TextCffScan_BoldWidth(32.0f), 2);
    CHECK_EQ_INT(TextCffScan_BoldWidth(75.0f), 2);
    CHECK_EQ_INT(TextCffScan_BoldWidth(76.0f), 3);
    CHECK_EQ_INT(TextCffScan_BoldWidth(120.0f), 3);
    CHECK_EQ_INT(TextCffScan_BoldWidth(121.0f), 4);
}

TEST(bold_adds_a_share_of_the_em_to_the_advance)
{
    CHECK(TextCffScan_BoldAdvance(15.0f) > 0.33);
    CHECK(TextCffScan_BoldAdvance(15.0f) < 0.34);
    CHECK(TextCffScan_BoldAdvance(32.0f) > 0.71);
    CHECK(TextCffScan_BoldAdvance(32.0f) < 0.74);
}
