#include "tests/test.h"
#include "th03/display/patterns.h"

TEST(score_digits_use_top_down_masks)
{
    const uint8_t *const zero = Patterns_GetScoreDigit(0);
    CHECK_EQ_INT(zero[0], 0);
    CHECK_EQ_INT(zero[1], 0x3e);
    CHECK_EQ_INT(zero[2], 0x43);
    CHECK_EQ_INT(zero[6], 0x61);
    CHECK_EQ_INT(zero[7], 0x3e);
    CHECK_EQ_INT(Patterns_GetScoreDigit(9)[4], 0x3f);
}

TEST(pellet_preshifts_retain_transfer_cel_dots)
{
    for (uint8_t shift = 0; shift < 16; shift++) {
        const uint32_t *const solid = Patterns_GetShiftedPellet(0, shift);
        CHECK_EQ_INT(solid[0], 0x3c000000u >> shift);
        CHECK_EQ_INT(solid[1], 0xff000000u >> shift);
        const uint32_t *const transfer = Patterns_GetShiftedPellet(1, shift);
        CHECK_EQ_INT(transfer[0], 0x18000000u >> shift);
        if (shift != 6 && shift != 14) {
            CHECK_EQ_INT(transfer[1], transfer[2]);
        }
    }
    CHECK_EQ_INT(Patterns_GetShiftedPellet(1, 6)[2], 0x01040000);
    CHECK_EQ_INT(Patterns_GetShiftedPellet(1, 14)[2], 0x00010400);
}
