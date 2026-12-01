#include "tests/test.h"
#include "th03/random.h"

TEST(lcg_matches_original_width_known_answers)
{
    RANDOM random;
    Random_Init(&random, 1);
    const uint16_t expected[] = { 346,   130,  10982, 1090,
                                  11656, 7117, 17595, 6415 };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        CHECK_EQ_INT(Random_U15(&random), expected[i]);
    }
}

TEST(refill_is_backward_and_keeps_cursor_and_word_alias)
{
    RANDOM random;
    Random_Init(&random, 1);
    random.cursor = 254;
    Random_Fill(&random);
    CHECK_EQ_INT(random.seed, 0x97493301);
    CHECK_EQ_INT(random.cursor, 254);
    CHECK_EQ_INT(random.bytes[0], 73);
    CHECK_EQ_INT(random.bytes[1], 70);
    CHECK_EQ_INT(random.bytes[254], 130);
    CHECK_EQ_INT(random.bytes[255], 90);
    CHECK_EQ_INT(Random_RingU16(&random), 0x5a82);
    CHECK_EQ_INT(Random_RingU16(&random), 90);
    CHECK_EQ_INT(random.cursor, 0);
    CHECK_EQ_INT(Random_RingU16(&random), 0x4649);
}

TEST(reseeding_keeps_the_existing_ring)
{
    RANDOM random;
    Random_Init(&random, 123);
    random.bytes[255] = 99;
    random.cursor = 255;
    Random_Seed(&random, 1);
    CHECK_EQ_INT(Random_RingU16(&random), 99);
    CHECK_EQ_INT(Random_U15(&random), 346);
}
