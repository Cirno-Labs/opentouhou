#include "tests/test.h"
#include "th03/background.h"
#include "th03/display/video.h"

#include "core/base/arena.h"

#include <string.h>

static RANDOM M_Random(void)
{
    RANDOM random;
    Random_Init(&random, 0x12345678);
    random.cursor = 173;
    for (size_t i = 0; i < 256; i++) {
        random.bytes[i] = (uint8_t)i;
    }
    return random;
}

TEST(all_characters_choose_one_shared_chain_and_preserve_the_rng_ring)
{
    for (uint8_t character = 0; character < 9; character++) {
        RANDOM random = M_Random();
        Background_Begin(&random, character);
        const BACKGROUND_VIEW view = Background_GetView();
        const bool first = character == 0 || character == 1 || character == 6;
        CHECK_EQ_INT(view.kind, first ? BACKGROUND_FIRST : BACKGROUND_SECOND);
        CHECK_EQ_INT(random.seed, first ? 0x5ad683b8 : 0x350e8e54);
        CHECK_EQ_INT(random.cursor, 173);
        CHECK_EQ_INT(random.bytes[255], 255);
        CHECK_EQ_INT(view.particles[0].center.x, 5470);
        CHECK_EQ_INT(view.particles[0].center.y, 2830);
        CHECK_EQ_INT(view.particles[0].image, first ? 1 : 3);
        CHECK_EQ_INT(view.particles[0].auxiliary, first ? 3932 : 0);
        CHECK_EQ_INT(view.particles[79].image, 0);
        CHECK_EQ_INT(view.particles[79].speed, 0);
        Background_Update(&random, 0, 0);
        CHECK_EQ_INT(random.seed, first ? 0xc5a74108 : 0x1058696c);
        if (!first) {
            CHECK_EQ_INT(Background_GetView().particles[40].velocity.y, 16);
            CHECK_EQ_INT(Background_GetView().particles[49].velocity.y, 16);
        }
    }
}

TEST(acceleration_switches_after_the_cutoff_and_draw_keeps_the_old_phase)
{
    for (uint8_t chain = 0; chain < 2; chain++) {
        RANDOM random = M_Random();
        Background_Begin(&random, chain == 0 ? 0 : 2);
        const uint16_t cutoff = chain == 0 ? 128 : 144;
        for (uint16_t frame = 0; frame <= cutoff; frame++) {
            Background_Update(&random, frame, frame);
        }
        CHECK(!Background_GetView().periodic);
        Background_Update(&random, cutoff + 1, cutoff + 1);
        CHECK(Background_GetView().periodic);
        CHECK(!Background_GetView().drawing_periodic);
        const uint32_t seed = random.seed;
        Background_Update(&random, cutoff + 2, cutoff + 2);
        CHECK(Background_GetView().drawing_periodic);
        CHECK_EQ_INT(random.seed, seed);
    }
}

TEST(periodic_turns_and_retry_keep_positions_and_history)
{
    RANDOM random = M_Random();
    Background_Begin(&random, 2);
    for (uint16_t frame = 0; frame < 146; frame++) {
        Background_Update(&random, frame, frame);
    }
    const uint32_t seed = random.seed;
    Background_Update(&random, 1024, 1024);
    CHECK_EQ_INT(Background_GetView().angle, 65);
    Background_Update(&random, 1025, 1025);
    CHECK_EQ_INT(Background_GetView().angle, 65);
    Background_Update(&random, 2048, 2048);
    CHECK_EQ_INT(Background_GetView().angle, 64);
    Background_Update(&random, 3072, 3072);
    CHECK_EQ_INT(Background_GetView().angle, 65);
    Background_Update(&random, 3136, 3136);
    CHECK_EQ_INT(Background_GetView().angle, 64);
    Background_Update(&random, 4056, 4056);
    CHECK_EQ_INT(Background_GetView().angle, 63);
    Background_Update(&random, 4064, 4064);
    CHECK_EQ_INT(Background_GetView().angle, 63);
    const BACKGROUND_VIEW before = Background_GetView();
    Background_ResetVelocity();
    const BACKGROUND_VIEW after = Background_GetView();
    CHECK_EQ_INT(after.angle, 64);
    CHECK(after.periodic);
    CHECK_EQ_INT(after.phase_frame, before.phase_frame);
    for (size_t i = 0; i < 80; i++) {
        CHECK_EQ_INT(after.particles[i].center.x, before.particles[i].center.x);
        CHECK_EQ_INT(after.particles[i].center.y, before.particles[i].center.y);
        CHECK_EQ_INT(after.particles[i].image, before.particles[i].image);
        CHECK_EQ_INT(after.particles[i].speed, before.particles[i].speed);
        CHECK_EQ_INT(after.particles[i].velocity.x, 0);
        CHECK_EQ_INT(after.particles[i].velocity.y, before.particles[i].speed);
    }
    Background_Update(&random, 0, 0);
    CHECK(Background_GetView().periodic);
    CHECK_EQ_INT(random.seed, seed);
}

TEST(drawing_uses_decoded_enemy_cells_and_keeps_simulation_state)
{
    ARENA arena;
    Arena_Init(&arena, "TH03 background test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Video_SetMode(VIDEO_200_LINES);
    PI_IMAGE enemy = { .width = 640,
                       .height = 192,
                       .pixels = Arena_AllocZ(&arena, 640 * 192) };
    enemy.pixels[496] = 8;
    enemy.pixels[512] = 9;
    enemy.pixels[2 * 640 + 496] = 5;
    enemy.pixels[18 * 640 + 496] = 6;
    RANDOM random = M_Random();
    Background_Begin(&random, 0);
    Background_Update(&random, 0, 0);
    const BACKGROUND_VIEW first = Background_GetView();
    Background_Draw(&enemy);
    const MATH16_VECTOR first_dot = first.particles[0].center;
    CHECK_EQ_INT(
        g_Video->pages[0]
                      [(Math16_ToPixel(first_dot.y) / 2) * 640
                       + Math16_ToPixel(first_dot.x)],
        10);
    const MATH16_VECTOR first_sprite = first.particles[47].center;
    CHECK_EQ_INT(
        g_Video->pages[0]
                      [(Math16_ToPixel(first_sprite.y) / 2) * 640
                       + Math16_ToPixel(first_sprite.x)],
        first.particles[47].image == 1 ? 5 : 6);
    random = M_Random();
    Background_Begin(&random, 2);
    for (uint16_t frame = 0; frame < 146; frame++) {
        Background_Update(&random, frame, frame);
    }
    for (uint16_t phase = 0; phase <= 8; phase += 8) {
        Background_Update(&random, 146 + phase, phase);
        const BACKGROUND_VIEW before = Background_GetView();
        Video_Clear();
        Background_Draw(&enemy);
        const MATH16_VECTOR point = before.particles[0].center;
        const size_t dot = (size_t)(Math16_ToPixel(point.y) / 2) * 640
            + Math16_ToPixel(point.x);
        CHECK_EQ_INT(g_Video->pages[0][dot], 13);
        const MATH16_VECTOR sprite = before.particles[40].center;
        const size_t at = (size_t)(Math16_ToPixel(sprite.y) / 2) * 640
            + Math16_ToPixel(sprite.x);
        CHECK_EQ_INT(g_Video->pages[0][at], phase == 0 ? 8 : 9);
        const BACKGROUND_VIEW after = Background_GetView();
        CHECK_EQ_INT(after.angle, before.angle);
        CHECK_EQ_INT(after.phase_frame, before.phase_frame);
        for (size_t i = 0; i < 80; i++) {
            CHECK_EQ_INT(
                after.particles[i].center.x, before.particles[i].center.x);
            CHECK_EQ_INT(
                after.particles[i].center.y, before.particles[i].center.y);
        }
    }
    Arena_Free(&arena);
}
