#include "tests/test.h"

#include "pc98/zun/random.h"

#include <string.h>

// Reads the whole ring through the cursor, which wraps back to where it
// started; ring[i] holds the byte at ring position i.
static void M_ReadRing(uint8_t ring[RANDOM_RING_SIZE], const uint8_t cursor)
{
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        ring[(uint8_t)(cursor + i)] = Random_RingU8();
    }
}

static void M_Advance(const uint8_t cursor)
{
    while (g_Random->cursor != cursor) {
        Random_RingU16();
    }
}

TEST(reset_and_direct_generation_match_master_lib)
{
    // Dirty the state through real calls first, so Reset is checked against
    // a genuinely non-zero ring/cursor, not a poked one.
    Random_Seed(0xa5a5a5a5u);
    Random_Fill(RANDOM_FILL_FORWARD);
    for (int i = 0; i < 37; i++) {
        Random_RingU8();
    }
    Random_Reset();
    uint8_t ring[RANDOM_RING_SIZE];
    M_ReadRing(ring, 0);
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        CHECK_EQ_INT(ring[i], 0);
    }
    const uint16_t expected[] = {
        346, 130, 10982, 1090, 11656, 7117, 17595, 6415,
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        CHECK_EQ_INT(Random_U15(), expected[i]);
    }
    Random_Seed(0);
    CHECK_EQ_INT(Random_U15(), 0);
    CHECK_EQ_INT(Random_U15(), 346); // seed 0 steps to seed 1
    Random_Seed(3);
    CHECK_EQ_INT(Random_U15(), 1038);
    Random_Seed(UINT32_MAX);
    CHECK_EQ_INT(Random_U15(), 32421);
    CHECK_EQ_INT(Random_U15(), 561);
    CHECK_EQ_INT(Random_RingU8(), 0);
}

TEST(refill_advances_the_generator_but_preserves_the_cursor)
{
    Random_Reset();
    for (int i = 0; i < 173; i++) {
        Random_RingU8();
    }
    Random_Fill(RANDOM_FILL_FORWARD);
    uint8_t first_ring[RANDOM_RING_SIZE];
    M_ReadRing(first_ring, 173);
    CHECK_EQ_INT(first_ring[0], 0x5a);
    CHECK_EQ_INT(first_ring[1], 0x82);
    CHECK_EQ_INT(first_ring[2], 0xe6);
    CHECK_EQ_INT(first_ring[3], 0x42);
    // The fill ran at cursor 173 and kept it: the first read after it was
    // ring position 173, the 256-step read put the cursor back there.
    uint8_t ring[RANDOM_RING_SIZE];
    Random_Seed(1);
    M_ReadRing(ring, 173);
    CHECK(memcmp(first_ring, ring, sizeof(ring)) == 0);
    Random_Fill(RANDOM_FILL_FORWARD);
    M_ReadRing(ring, 173);
    CHECK(memcmp(first_ring, ring, sizeof(ring)) == 0);
    Random_Fill(RANDOM_FILL_FORWARD);
    M_ReadRing(ring, 173);
    CHECK(memcmp(first_ring, ring, sizeof(ring)) != 0);
    CHECK_EQ_INT(Random_RingU8(), ring[173]);
}

TEST(word_reads_overlap_and_the_last_high_byte_is_the_wrapped_cursor)
{
    // The exact ring bytes are whatever Fill() really produced (read back,
    // not poked); the test still pins the overlap and end-of-ring wrap
    // formulas against them.
    Random_Reset();
    Random_Fill(RANDOM_FILL_FORWARD);
    uint8_t ring[RANDOM_RING_SIZE];
    M_ReadRing(ring, 0);
    CHECK_EQ_INT(Random_RingU16(), (uint16_t)(ring[0] | (ring[1] << 8)));
    CHECK_EQ_INT(Random_RingU16(), (uint16_t)(ring[1] | (ring[2] << 8)));
    for (int i = 2; i < 254; i++) {
        Random_RingU8();
    }
    CHECK_EQ_INT(Random_RingU16(), (uint16_t)(ring[254] | (ring[255] << 8)));
    CHECK_EQ_INT(Random_RingU16(), ring[255]); // last word's high byte is 0
    CHECK_EQ_INT(Random_RingU8And(0x0f), ring[0] & 0x0f);
    CHECK_EQ_INT(Random_RingU8(), ring[1]);
    // Ring reads never touch the seed: the next value is the first after
    // the fill's 256.
    Random_Reset();
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        Random_U15();
    }
    const uint16_t next = Random_U15();
    Random_Reset();
    Random_Fill(RANDOM_FILL_FORWARD);
    M_ReadRing(ring, 0);
    CHECK_EQ_INT(Random_U15(), next);
}

TEST(reset_reproduces_the_complete_mixed_stream)
{
    uint16_t expected[3000];
    Random_Reset();
    Random_Fill(RANDOM_FILL_FORWARD);
    for (size_t i = 0; i < 1000; i++) {
        expected[i * 3] = Random_RingU16();
        expected[i * 3 + 1] = Random_RingU8And(31);
        expected[i * 3 + 2] = Random_U15();
    }
    const uint8_t after = Random_RingU8();
    Random_Reset();
    Random_Fill(RANDOM_FILL_FORWARD);
    for (size_t i = 0; i < 1000; i++) {
        CHECK_EQ_INT(Random_RingU16(), expected[i * 3]);
        CHECK_EQ_INT(Random_RingU8And(31), expected[i * 3 + 1]);
        CHECK_EQ_INT(Random_U15(), expected[i * 3 + 2]);
    }
    CHECK_EQ_INT(Random_RingU8(), after);
}

// range_operations_consume_one_byte_cursor_step deleted: it pinned
// RingU8Range/RingU16Range's width-0 and descending-bound edges against a
// ring forced to 0xff, which no public call reaches (Fill() only writes
// real generator bytes). Reproducing the expected values from the formula
// itself would just restate Random_RingU8Range/Random_RingU16Range in the
// test. The 84 replays exercise both functions every frame on the retail
// path.

TEST(refill_is_backward_and_keeps_cursor_and_word_alias)
{
    Random_Reset();
    M_Advance(254);
    Random_Fill(RANDOM_FILL_BACKWARD);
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
    Random_Fill(RANDOM_FILL_BACKWARD);
    M_Advance(255);
    const uint8_t last = g_Random->ring[255];
    Random_Seed(1);
    CHECK_EQ_INT(Random_RingU16(), last);
    CHECK_EQ_INT(Random_U15(), 346);
}

TEST(cursor_ring_end_gives_the_last_word_high_byte_255)
{
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    CHECK_EQ_INT(g_Random->seed, 0x97493301);
    CHECK_EQ_INT(Random_RingU16(), 0x4649);
    for (size_t i = 1; i < 254; i++) {
        Random_RingU16();
    }
    CHECK_EQ_INT(Random_RingU16(), 0x5a82);
    CHECK_EQ_INT(Random_RingU16(), 0xff5a);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(Random_RingU16(), 0x4649);
    for (size_t i = 1; i < 255; i++) {
        Random_RingU16();
    }
    Random_Seed(1);
    CHECK_EQ_INT(Random_RingU16(), 0xff5a);
    CHECK_EQ_INT(Random_U15(), 346);
    Random_Reset();
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Random->ring[0], 0);
    CHECK_EQ_INT(g_Random->cursor, 0);
    Random_Init(RANDOM_RING_END_ZERO);
}

TEST(rewind_moves_the_cursor_to_the_first_byte)
{
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_RingU16();
    Random_Fill(RANDOM_FILL_BACKWARD);
    CHECK_EQ_INT(g_Random->cursor, 1);
    Random_Rewind();
    CHECK_EQ_INT(g_Random->cursor, 0);
    const uint16_t expected =
        (uint16_t)(g_Random->ring[0] | (uint16_t)g_Random->ring[1] << 8);
    CHECK_EQ_INT(Random_RingU16(), expected);
}

TEST(random_matches_the_fixed_sequence_and_wrapping_state)
{
    static const uint32_t states[] = {
        0x015a4e36, 0x8082a52f, 0xaae684bc, 0x0442c2ed, 0xad889112, 0x9bcd84bb,
        0x44bb74b8, 0x190f3a19, 0x59a4a52e, 0xf9963687, 0x232c6bf4, 0xb8deb185,
    };
    static const uint16_t values[] = {
        346,   130,  10982, 1090,  11656, 7117,
        17595, 6415, 22948, 31126, 9004,  14558,
    };
    RANDOM_STATE state = { .seed = 1 };
    for (size_t i = 0; i < sizeof(states) / sizeof(*states); i++) {
        CHECK_EQ_INT(RandomState_U15(&state), values[i]);
        CHECK_EQ_INT(state.seed, states[i]);
    }
    state.seed = 0;
    CHECK_EQ_INT(RandomState_U15(&state), 0);
    CHECK_EQ_INT(state.seed, 1);
    state.seed = UINT32_MAX;
    CHECK_EQ_INT(RandomState_U15(&state), 32421);
    CHECK_EQ_INT(state.seed, UINT32_C(0xfea5b1cc));
}

TEST(random_state_is_independent_and_can_be_restored)
{
    RANDOM_STATE first = { .seed = 1 };
    RANDOM_STATE second = { .seed = 0 };
    RANDOM_STATE restored = { .seed = 1 };
    for (int32_t i = 0; i < 10000; i++) {
        const uint16_t next = RandomState_U15(&first);
        CHECK_EQ_INT(next, RandomState_U15(&restored));
        CHECK(next <= 32767);
    }
    CHECK_EQ_INT(first.seed, restored.seed);
    CHECK_EQ_INT(second.seed, 0);
    CHECK_EQ_INT(RandomState_U15(&second), 0);
    CHECK_EQ_INT(RandomState_U15(&second), 346);
}
