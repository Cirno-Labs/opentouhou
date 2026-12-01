#include "tests/test.h"
#include "th03/collision.h"

static bool M_IsSet(const uint8_t player, const uint16_t x, const uint16_t y)
{
    MATH16_VECTOR position;
    return Collision_Query(
        player, (MATH16_VECTOR) { x * 32, y * 32 }, 1, 100, &position);
}

static size_t M_Count(const uint8_t player)
{
    size_t count = 0;
    for (uint16_t x = 0; x < 144; x++) {
        for (uint16_t y = 0; y < 184; y++) {
            count += M_IsSet(player, x, y);
        }
    }
    return count;
}

TEST(rectangle_stamps_sparse_rows_and_clear_covers_both_players)
{
    Collision_Clear();
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 512 }, 24, 24);
    CHECK_EQ_INT(M_Count(0), 144);
    CHECK_EQ_INT(M_Count(1), 0);
    for (uint16_t x = 60; x < 84; x++) {
        for (uint16_t y = 0; y < 32; y++) {
            CHECK_EQ_INT(M_IsSet(0, x, y), y >= 4 && y <= 24 && y % 4 == 0);
        }
    }
    Collision_MarkRectangle(1, (MATH16_VECTOR) { 64, 64 }, 12, 12);
    CHECK_EQ_INT(M_Count(1), 16);
    CHECK(M_IsSet(1, 0, 0));
    CHECK(M_IsSet(1, 7, 4));
    CHECK(!M_IsSet(1, 8, 4));
    Collision_Clear();
    CHECK_EQ_INT(M_Count(0), 0);
    CHECK_EQ_INT(M_Count(1), 0);
}

TEST(rectangle_bottom_clip_and_zero_height_keep_the_first_write)
{
    Collision_Clear();
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, 5870 }, 6, 0);
    CHECK_EQ_INT(M_Count(0), 6);
    CHECK(M_IsSet(0, 72, 183));
    Collision_MarkRectangle(1, (MATH16_VECTOR) { 2304, 5870 }, 6, 2);
    CHECK_EQ_INT(M_Count(1), 6);
    CHECK(M_IsSet(1, 72, 182));
    CHECK(!M_IsSet(1, 72, 183));
    Collision_Clear();
    Collision_MarkRectangle(0, (MATH16_VECTOR) { 2304, -1 }, 24, 24);
    Collision_MarkRectangle(1, (MATH16_VECTOR) { 2304, 5888 }, 24, 24);
    CHECK_EQ_INT(M_Count(0), 0);
    CHECK_EQ_INT(M_Count(1), 0);
}

TEST(vertical_zero_height_continues_to_the_bottom_and_merges_bits)
{
    Collision_Clear();
    Collision_MarkColumn(0, (MATH16_VECTOR) { 2304, 512 }, 0);
    CHECK_EQ_INT(M_Count(0), 168);
    CHECK(!M_IsSet(0, 72, 15));
    CHECK(M_IsSet(0, 72, 16));
    CHECK(M_IsSet(0, 72, 183));
    Collision_MarkColumn(0, (MATH16_VECTOR) { 2304, 512 }, 8);
    CHECK_EQ_INT(M_Count(0), 168);
    Collision_MarkColumn(1, (MATH16_VECTOR) { 4496, 5856 }, 8);
    CHECK_EQ_INT(M_Count(1), 1);
    CHECK(M_IsSet(1, 140, 183));
    Collision_MarkColumn(1, (MATH16_VECTOR) { 4608, 5856 }, 8);
    CHECK_EQ_INT(M_Count(1), 1);
}

TEST(slopes_start_at_the_right_endpoint_and_leave_even_rows_empty)
{
    Collision_Clear();
    Collision_MarkSlope(0, 96, 4511, 2);
    Collision_MarkSlope(1, 4511, 96, 2);
    CHECK_EQ_INT(M_Count(0), 182);
    CHECK_EQ_INT(M_Count(1), 182);
    CHECK(M_IsSet(0, 140, 183));
    CHECK(M_IsSet(0, 141, 183));
    CHECK(M_IsSet(0, 4, 3));
    CHECK(M_IsSet(1, 3, 183));
    CHECK(M_IsSet(1, 4, 183));
    for (uint16_t y = 0; y < 184; y += 2) {
        for (uint16_t x = 0; x < 144; x++) {
            CHECK(!M_IsSet(0, x, y));
            CHECK(!M_IsSet(1, x, y));
        }
    }
}

TEST(query_reports_coarse_column_and_scan_top_and_keeps_misses_untouched)
{
    Collision_Clear();
    Collision_MarkColumn(0, (MATH16_VECTOR) { 80 * 32, 20 * 32 }, 1);
    MATH16_VECTOR position = { -17, -19 };
    CHECK(Collision_Query(
        0, (MATH16_VECTOR) { 80 * 32, 21 * 32 }, 8, 100, &position));
    CHECK_EQ_INT(position.x, 2560);
    CHECK_EQ_INT(position.y, 544);
    position = (MATH16_VECTOR) { -17, -19 };
    CHECK(!Collision_Query(
        1, (MATH16_VECTOR) { 80 * 32, 21 * 32 }, 8, 100, &position));
    CHECK_EQ_INT(position.x, -17);
    CHECK_EQ_INT(position.y, -19);
}

TEST(wide_cpu_edge_scans_retain_gameplay_alias_hits_on_an_empty_map)
{
    static const struct {
        uint8_t player;
        int16_t x;
        int16_t y;
        uint16_t size;
        int16_t tone;
        MATH16_VECTOR collision;
    } cases[] = {
        { 0, 8, 336, 32, 100, { 0, 4864 } },
        { 0, 8, 336, 32, 0, { 0, 4864 } },
        { 0, 16, 336, 32, 100, { 0, 4864 } },
        { 0, 32, 336, 48, 100, { 0, 4608 } },
        { 0, 48, 336, 64, 100, { 0, 4352 } },
        { 0, 64, 336, 80, 100, { 0, 4096 } },
        { 1, 8, 336, 32, 100, { 256, 4864 } },
        { 1, 16, 336, 32, 100, { 0, 4864 } },
        { 1, 67, 203, 80, 100, { 256, 1952 } },
        { 1, 67, 197, 80, 100, { 256, 1856 } },
        { 0, 8, 276, 32, 100, { 0, 3904 } },
        { 1, 15, 341, 20, 100, { 256, 5120 } },
    };
    Collision_Clear();
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        MATH16_VECTOR position;
        CHECK(Collision_Query(
            cases[i].player,
            (MATH16_VECTOR) { cases[i].x * 16, cases[i].y * 16 }, cases[i].size,
            cases[i].tone, &position));
        CHECK_EQ_INT(position.x, cases[i].collision.x);
        CHECK_EQ_INT(position.y, cases[i].collision.y);
    }
}

TEST(bottom_left_cpu_scan_hits_the_startup_allocation_marker)
{
    Collision_Clear();
    MATH16_VECTOR position;
    CHECK(
        Collision_Query(1, (MATH16_VECTOR) { 342, 5578 }, 32, 100, &position));
    CHECK_EQ_INT(position.x, 0);
    CHECK_EQ_INT(position.y, 5056);
    CHECK_EQ_INT(Collision_GetLastHit().x, position.x);
    CHECK_EQ_INT(Collision_GetLastHit().y, position.y);
}

TEST(bottom_cpu_scan_reaches_the_next_column_after_the_signal_handlers)
{
    Collision_Clear();
    MATH16_VECTOR position;
    CHECK(
        Collision_Query(1, (MATH16_VECTOR) { 438, 5632 }, 32, 100, &position));
    CHECK_EQ_INT(position.x, 256);
    CHECK_EQ_INT(position.y, 5120);
}
