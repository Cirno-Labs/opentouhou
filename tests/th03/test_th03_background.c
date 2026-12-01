#include "tests/test.h"
#include "tests/th03/fakes/random.h"
#include "th03/background.h"
#include "th03/display/video.h"

#include "core/base/arena.h"

#include <string.h>

static void M_Random(void)
{
    Random_Reset();
    Random_Seed(0x12345678);
    fake_Random.cursor = 173;
    for (size_t i = 0; i < 256; i++) {
        fake_Random.ring[i] = (uint8_t)i;
    }
}

static PI_IMAGE M_Picture(ARENA *const arena)
{
    Arena_Init(arena, "TH03 background test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Video_SetMode(VIDEO_200_LINES);
    PI_IMAGE enemy = { .width = 640,
                       .height = 192,
                       .pixels = Arena_AllocZ(arena, 640 * 192) };
    enemy.pixels[496] = 8;
    enemy.pixels[512] = 9;
    enemy.pixels[2 * 640 + 496] = 5;
    enemy.pixels[18 * 640 + 496] = 6;
    return enemy;
}

TEST(all_characters_choose_one_shared_chain_and_preserve_the_rng_ring)
{
    for (uint8_t character = 0; character < 9; character++) {
        M_Random();
        const RANDOM_STATE before = fake_Random;
        Background_Begin(character);
        const bool first = character == 0 || character == 1 || character == 6;
        CHECK_EQ_INT(fake_Random.seed, first ? 0x5ad683b8 : 0x350e8e54);
        CHECK_EQ_INT(fake_Random.cursor, before.cursor);
        CHECK(
            memcmp(fake_Random.ring, before.ring, sizeof(fake_Random.ring))
            == 0);
        Background_Update(0, 0);
        CHECK_EQ_INT(fake_Random.seed, first ? 0xc5a74108 : 0x1058696c);
    }
}

TEST(acceleration_consumes_rng_through_the_cutoff_then_periodic_motion_stops_it)
{
    for (uint8_t chain = 0; chain < 2; chain++) {
        M_Random();
        Background_Begin(chain == 0 ? 0 : 2);
        const uint16_t cutoff = chain == 0 ? 128 : 144;
        for (uint16_t frame = 0; frame <= cutoff; frame++) {
            const uint32_t before = fake_Random.seed;
            Background_Update(frame, frame);
            CHECK(fake_Random.seed != before);
        }
        const uint32_t before = fake_Random.seed;
        Background_Update(cutoff + 1, cutoff + 1);
        CHECK(fake_Random.seed != before);
        const uint32_t after = fake_Random.seed;
        Background_Update(cutoff + 2, cutoff + 2);
        CHECK_EQ_INT(fake_Random.seed, after);
    }
}

TEST(retry_keeps_the_pending_page_positions_and_periodic_rng_history)
{
    ARENA arena;
    const PI_IMAGE enemy = M_Picture(&arena);
    M_Random();
    Background_Begin(2);
    for (uint16_t frame = 0; frame < 146; frame++) {
        Background_Update(frame, frame);
    }
    static const uint16_t turns[] = {
        1024, 1025, 2048, 3072, 3136, 4056, 4064
    };
    for (size_t i = 0; i < sizeof(turns) / sizeof(turns[0]); i++) {
        Background_Update(turns[i], turns[i]);
    }
    const RANDOM_STATE before = fake_Random;
    Background_Draw(&enemy);
    uint8_t *const pending = Arena_Alloc(&arena, VIDEO_VISIBLE_SIZE / 2);
    memcpy(pending, g_Video->pages[0], VIDEO_VISIBLE_SIZE / 2);
    Background_ResetVelocity();
    CHECK(memcmp(pending, g_Video->pages[0], VIDEO_VISIBLE_SIZE / 2) == 0);
    Video_Clear();
    Background_Draw(&enemy);
    CHECK(memcmp(pending, g_Video->pages[0], VIDEO_VISIBLE_SIZE / 2) == 0);
    CHECK_EQ_INT(fake_Random.seed, before.seed);
    CHECK_EQ_INT(fake_Random.cursor, before.cursor);
    CHECK(memcmp(fake_Random.ring, before.ring, sizeof(fake_Random.ring)) == 0);
    Background_Update(0, 0);
    CHECK_EQ_INT(fake_Random.seed, before.seed);
    Arena_Free(&arena);
}

TEST(drawing_uses_decoded_enemy_cells_and_the_periodic_animation_phase)
{
    ARENA arena;
    const PI_IMAGE enemy = M_Picture(&arena);
    M_Random();
    Background_Begin(0);
    Background_Update(0, 0);
    Background_Draw(&enemy);
    CHECK_EQ_INT(g_Video->pages[0][88 * 640 + 341], 10);
    CHECK_EQ_INT(g_Video->pages[0][179 * 640 + 220], 5);
    M_Random();
    Background_Begin(2);
    for (uint16_t frame = 0; frame < 146; frame++) {
        Background_Update(frame, frame);
    }
    for (uint16_t phase = 0; phase <= 8; phase += 8) {
        Background_Update(146 + phase, phase);
        Video_Clear();
        Background_Draw(&enemy);
        const size_t row = phase == 0 ? 151 : 154;
        CHECK_EQ_INT(g_Video->pages[0][row * 640 + 341], 13);
        CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 67], phase == 0 ? 8 : 9);
    }
    Arena_Free(&arena);
}

TEST(extra_draws_leave_the_following_motion_and_rng_unchanged)
{
    ARENA arena;
    const PI_IMAGE enemy = M_Picture(&arena);
    uint8_t *const expected = Arena_Alloc(&arena, VIDEO_VISIBLE_SIZE / 2);
    RANDOM_STATE control;
    for (uint8_t run = 0; run < 2; run++) {
        M_Random();
        Background_Begin(2);
        for (uint16_t frame = 0; frame < 1100; frame++) {
            Background_Update(frame, frame);
            if (run != 0) {
                Background_Draw(&enemy);
                Background_Draw(&enemy);
            }
        }
        Video_Clear();
        Background_Draw(&enemy);
        if (run == 0) {
            control = fake_Random;
            memcpy(expected, g_Video->pages[0], VIDEO_VISIBLE_SIZE / 2);
        } else {
            CHECK(
                memcmp(expected, g_Video->pages[0], VIDEO_VISIBLE_SIZE / 2)
                == 0);
            CHECK_EQ_INT(fake_Random.seed, control.seed);
            CHECK_EQ_INT(fake_Random.cursor, control.cursor);
            CHECK(
                memcmp(fake_Random.ring, control.ring, sizeof(fake_Random.ring))
                == 0);
        }
    }
    Arena_Free(&arena);
}
