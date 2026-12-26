#include "tests/test.h"

#include "core/text/tt_scan.h"

#include <math.h>
#include <stdlib.h>

typedef struct {
    int32_t count;
    int32_t points[4][6];
    int32_t first_row[4];
    int32_t row_count[4];
    int32_t xs[4][64];
    bool curved[4];
} M_PIECES;

static void M_Collect(
    void *const user, const int32_t points[6], const int32_t first_row,
    const int32_t row_count, const int32_t *const xs)
{
    M_PIECES *const pieces = user;
    const int32_t i = pieces->count++;
    for (int32_t k = 0; k < 6; k++) {
        pieces->points[i][k] = points[k];
    }
    pieces->first_row[i] = first_row;
    pieces->row_count[i] = row_count;
    pieces->curved[i] = xs != nullptr;
    for (int32_t k = 0; k < row_count && k < 64; k++) {
        pieces->xs[i][k] = xs[k];
    }
}

TEST(a_quarter_curve_crosses_each_row_next_to_the_curve)
{
    const int32_t spline[6] = { 0, 0, 640, 0, 640, 640 };
    M_PIECES pieces = {};
    TextTtScan_Spline(spline, M_Collect, &pieces);
    CHECK_EQ_INT(pieces.count, 1);
    CHECK_EQ_INT(pieces.first_row[0], 0);
    CHECK_EQ_INT(pieces.row_count[0], 10);
    for (int32_t row = 0; row < 10; row++) {
        const double t = sqrt((64.0 * row + 32.0) / 640.0);
        const double x = 640.0 * (1.0 - (1.0 - t) * (1.0 - t));
        const int32_t crossing = pieces.xs[0][row];
        CHECK_EQ_INT(crossing % 64, 0);
        CHECK(fabs(crossing - x) <= 32.0);
    }
}

TEST(a_curve_that_turns_in_y_splits_at_the_turn)
{
    const int32_t spline[6] = { 0, 0, 320, 640, 640, 0 };
    M_PIECES pieces = {};
    TextTtScan_Spline(spline, M_Collect, &pieces);
    CHECK_EQ_INT(pieces.count, 2);
    CHECK_EQ_INT(pieces.points[0][4], 320);
    CHECK_EQ_INT(pieces.points[0][5], 320);
    CHECK_EQ_INT(pieces.points[1][0], 320);
    CHECK_EQ_INT(pieces.points[1][1], 320);
    CHECK(pieces.curved[0] && pieces.curved[1]);
}

TEST(a_straight_spline_is_handed_on_as_a_line)
{
    const int32_t spline[6] = { 0, 0, 100, 200, 200, 400 };
    M_PIECES pieces = {};
    TextTtScan_Spline(spline, M_Collect, &pieces);
    CHECK_EQ_INT(pieces.count, 1);
    CHECK(!pieces.curved[0]);
    CHECK_EQ_INT(pieces.row_count[0], 0);
}
