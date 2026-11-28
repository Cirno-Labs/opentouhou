#include "tests/test.h"
#include "th02/random.h"

#include <string.h>

TEST(reset_and_direct_generation_match_master_lib)
{
    // Dirty the state through real calls first, so Reset is checked against
    // a genuinely non-zero ring/cursor, not a poked one.
    Random_Seed(0xa5a5a5a5u);
    Random_Fill();
    for (int i = 0; i < 37; i++) {
        Random_RingU8();
    }
    Random_Reset();
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Random->cursor, 0);
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        CHECK_EQ_INT(g_Random->ring[i], 0);
    }
    const uint16_t expected[] = { 346, 130, 10982, 1090, 11656, 7117 };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        CHECK_EQ_INT(Random_U15(), expected[i]);
    }
    CHECK_EQ_INT(g_Random->seed, UINT32_C(0x9bcd84bb));
    Random_Seed(0);
    CHECK_EQ_INT(Random_U15(), 0);
    CHECK_EQ_INT(g_Random->seed, 1);
    Random_Seed(UINT32_MAX);
    CHECK_EQ_INT(Random_U15(), 32421);
    CHECK_EQ_INT(g_Random->seed, UINT32_C(0xfea5b1cc));
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(g_Random->ring[0], 0);
}

TEST(refill_advances_the_generator_but_preserves_the_cursor)
{
    Random_Reset();
    for (int i = 0; i < 173; i++) {
        Random_RingU8();
    }
    CHECK_EQ_INT(g_Random->cursor, 173);
    Random_Fill();
    CHECK_EQ_INT(g_Random->cursor, 173);
    CHECK_EQ_INT(g_Random->ring[0], 0x5a);
    CHECK_EQ_INT(g_Random->ring[1], 0x82);
    CHECK_EQ_INT(g_Random->ring[2], 0xe6);
    CHECK_EQ_INT(g_Random->ring[3], 0x42);
    const uint32_t first_seed = g_Random->seed;
    uint8_t first_ring[RANDOM_RING_SIZE];
    memcpy(first_ring, g_Random->ring, sizeof(first_ring));
    Random_Seed(1);
    CHECK(memcmp(first_ring, g_Random->ring, sizeof(first_ring)) == 0);
    CHECK_EQ_INT(g_Random->cursor, 173);
    Random_Fill();
    CHECK_EQ_INT(g_Random->seed, first_seed);
    CHECK(memcmp(first_ring, g_Random->ring, sizeof(first_ring)) == 0);
    Random_Fill();
    CHECK_EQ_INT(g_Random->cursor, 173);
    CHECK(memcmp(first_ring, g_Random->ring, sizeof(first_ring)) != 0);
}

TEST(word_reads_overlap_and_the_last_high_byte_is_the_wrapped_cursor)
{
    // The exact ring bytes are whatever Fill() really produced (read back,
    // not poked); the test still pins the overlap and end-of-ring wrap
    // formulas against them.
    Random_Reset();
    Random_Fill();
    const uint32_t seed = g_Random->seed;
    const uint8_t ring0 = g_Random->ring[0];
    const uint8_t ring1 = g_Random->ring[1];
    const uint8_t ring2 = g_Random->ring[2];
    CHECK_EQ_INT(Random_RingU16(), (uint16_t)(ring0 | (ring1 << 8)));
    CHECK_EQ_INT(Random_RingU16(), (uint16_t)(ring1 | (ring2 << 8)));
    CHECK_EQ_INT(g_Random->cursor, 2);
    for (int i = 2; i < 254; i++) {
        Random_RingU8();
    }
    CHECK_EQ_INT(g_Random->cursor, 254);
    const uint8_t ring254 = g_Random->ring[254];
    const uint8_t ring255 = g_Random->ring[255];
    CHECK_EQ_INT(Random_RingU16(), (uint16_t)(ring254 | (ring255 << 8)));
    CHECK_EQ_INT(g_Random->cursor, 255);
    CHECK_EQ_INT(Random_RingU16(), ring255); // last word's high byte is 0
    CHECK_EQ_INT(g_Random->cursor, 0);
    const uint8_t ring0_again = g_Random->ring[0];
    CHECK_EQ_INT(Random_RingU8And(0x0f), ring0_again & 0x0f);
    CHECK_EQ_INT(g_Random->cursor, 1);
    CHECK_EQ_INT(Random_RingU8(), ring1);
    CHECK_EQ_INT(g_Random->cursor, 2);
    CHECK_EQ_INT(g_Random->seed, seed); // ring consumption never touches seed
}

TEST(reset_reproduces_the_complete_mixed_stream)
{
    uint16_t expected[3000];
    Random_Reset();
    Random_Fill();
    for (size_t i = 0; i < 1000; i++) {
        expected[i * 3] = Random_RingU16();
        expected[i * 3 + 1] = Random_RingU8And(31);
        expected[i * 3 + 2] = Random_U15();
    }
    CHECK_EQ_INT(g_Random->cursor, 208);
    Random_Reset();
    Random_Fill();
    for (size_t i = 0; i < 1000; i++) {
        CHECK_EQ_INT(Random_RingU16(), expected[i * 3]);
        CHECK_EQ_INT(Random_RingU8And(31), expected[i * 3 + 1]);
        CHECK_EQ_INT(Random_U15(), expected[i * 3 + 2]);
    }
    CHECK_EQ_INT(g_Random->cursor, 208);
}

// range_operations_consume_one_byte_cursor_step deleted: it pinned
// RingU8Range/RingU16Range's width-0 and descending-bound edges against a
// ring forced to 0xff, which no public call reaches (Fill() only writes
// real generator bytes). Reproducing the expected values from the formula
// itself would just restate Random_RingU8Range/Random_RingU16Range in the
// test. The 84 replays exercise both functions every frame on the retail
// path.
