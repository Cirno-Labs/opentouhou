#include "tests/test.h"
#include "th03/random.h"

static void M_Advance(const uint8_t cursor)
{
    while (g_Random->cursor != cursor) {
        Random_RingU16();
    }
}

TEST(lcg_matches_original_width_known_answers)
{
    Random_Reset();
    const uint16_t expected[] = { 346,   130,  10982, 1090,
                                  11656, 7117, 17595, 6415 };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        CHECK_EQ_INT(Random_U15(), expected[i]);
    }
}

TEST(refill_is_backward_and_keeps_cursor_and_word_alias)
{
    Random_Reset();
    M_Advance(254);
    Random_Fill();
    CHECK_EQ_INT(g_Random->seed, 0x97493301);
    CHECK_EQ_INT(g_Random->cursor, 254);
    CHECK_EQ_INT(g_Random->ring[0], 73);
    CHECK_EQ_INT(g_Random->ring[1], 70);
    CHECK_EQ_INT(g_Random->ring[254], 130);
    CHECK_EQ_INT(g_Random->ring[255], 90);
    CHECK_EQ_INT(Random_RingU16(), 0x5a82);
    CHECK_EQ_INT(Random_RingU16(), 90);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(Random_RingU16(), 0x4649);
}

TEST(reseeding_keeps_the_existing_ring)
{
    Random_Reset();
    Random_Seed(123);
    Random_Fill();
    M_Advance(255);
    const uint8_t last = g_Random->ring[255];
    Random_Seed(1);
    CHECK_EQ_INT(Random_RingU16(), last);
    CHECK_EQ_INT(Random_U15(), 346);
}
