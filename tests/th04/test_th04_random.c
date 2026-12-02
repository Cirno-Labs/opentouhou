#include "tests/test.h"
#include "th04/random.h"

#include "core/base/utils.h"

static const uint16_t m_Values[] = {
    346, 130, 10982, 1090, 11656, 7117, 17595, 6415,
};

TEST(lcg_matches_known_process_values)
{
    Random_Reset();
    for (size_t i = 0; i < ARRAY_SIZE(m_Values); i++) {
        CHECK_EQ_INT(Random_Next(), m_Values[i]);
    }
    Random_Seed(3);
    CHECK_EQ_INT(Random_Next(), 1038);
}

TEST(ring_fills_backward_and_reads_the_preincrement_cursor_at_wrap)
{
    Random_Reset();
    Random_Fill();
    CHECK_EQ_INT(g_Random->seed, 0x97493301);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(Random_NextRing(), 0x4649);
    for (size_t i = 1; i < 254; i++) {
        Random_NextRing();
    }
    CHECK_EQ_INT(Random_NextRing(), 0x5a82);
    CHECK_EQ_INT(Random_NextRing(), 0xff5a);
    CHECK_EQ_INT(g_Random->cursor, 0);
    CHECK_EQ_INT(Random_NextRing(), 0x4649);
}

TEST(refill_resets_cursor_but_reseed_preserves_ring)
{
    Random_Reset();
    Random_Fill();
    for (size_t i = 0; i < 255; i++) {
        Random_NextRing();
    }
    Random_Seed(1);
    CHECK_EQ_INT(Random_NextRing(), 0xff5a);
    CHECK_EQ_INT(Random_Next(), 346);
    Random_NextRing();
    Random_Fill();
    CHECK_EQ_INT(g_Random->cursor, 0);
    const uint16_t expected =
        (uint16_t)(g_Random->ring[0] | (uint16_t)g_Random->ring[1] << 8);
    CHECK_EQ_INT(Random_NextRing(), expected);
    Random_Reset();
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Random->ring[0], 0);
    CHECK_EQ_INT(g_Random->cursor, 0);
}
