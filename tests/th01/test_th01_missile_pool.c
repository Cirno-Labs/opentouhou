#include "tests/test.h"
#include "tests/th01/fakes/audio.h"
#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/player.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/missile_pool.h"

#include "core/base/memory.h"

#include <string.h>

TEST(pool_holds_fifty_until_reset)
{
    Fake_Reset();
    Th01Test_ResetWorld();
    MissilePool_Init();
    for (int32_t round = 0; round < 2; round++) {
        for (int32_t i = 0; i < 50; i++) {
            CHECK(MissilePool_Add(100, 200, -1.99, 0.99, -7));
        }
        CHECK(!MissilePool_Add(0, 0, 0, 0, 0));
        MissilePool_Reset();
    }
}

TEST(interlace_motion_and_explosion_lifetime)
{
    Fake_Reset();
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[5 * 1024] = {};
    PTN sprites = { .count = 5, .pixels = pixels };
    MissilePool_Init();
    fake_Player = (PLAYER) { .left = 300 };
    CHECK(MissilePool_Add(623, 100, 2, 0, 0));
    // Leaves the field on its first move, in the other field.
    MissilePool_UpdateAndRender(1, &sprites);
    // Explodes for two frames of its own field, then frees with a sound.
    MissilePool_UpdateAndRender(0, &sprites);
    MissilePool_UpdateAndRender(1, &sprites);
    CHECK_EQ_INT(Fake_CallCount("Audio_PlayEffect"), 0);
    MissilePool_UpdateAndRender(0, &sprites);
    CHECK_EQ_INT(Fake_CallCount("Audio_PlayEffect"), 1);
    CHECK_EQ_INT(fake_Audio.effect, AUDIO_EFFECT_PELLET);
    CHECK(!fake_Player.is_hit);
    Mem_Free(g_Video->pages[0]);
}

TEST(lethal_current_coordinates_ignore_field_and_sliding)
{
    Fake_Reset();
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[5 * 1024] = {};
    PTN sprites = { .count = 5, .pixels = pixels };
    const int16_t xs[] = { 292, 293, 323, 324 };
    const int16_t ys[] = { 360, 361, 399, 400 };
    for (int32_t x = 0; x < 4; x++) {
        for (int32_t y = 0; y < 4; y++) {
            MissilePool_Reset();
            CHECK(MissilePool_Add(xs[x], ys[y], 0, 0, 0));
            fake_Player = (PLAYER) { .left = 300, .sliding = true };
            MissilePool_UpdateAndRender(1, &sprites);
            CHECK(fake_Player.is_hit == (x > 0 && x < 3 && y > 0 && y < 3));
            fake_Player.is_hit = false;
            fake_Player.invincible = true;
            MissilePool_UpdateAndRender(1, &sprites);
            CHECK(!fake_Player.is_hit);
        }
    }
    Mem_Free(g_Video->pages[0]);
}

TEST(unaligned_quarters_and_word_rounded_restore)
{
    Fake_Reset();
    Th01Test_ResetWorld();
    uint8_t pixels[5 * 1024];
    memset(pixels, 15, sizeof(pixels));
    // Moving straight up is angle 192: image 3, quarter 0.
    pixels[3 * 1024] = 3;
    pixels[3 * 1024 + 15] = 5;
    PTN sprites = { .count = 5, .pixels = pixels };
    CHECK(IS_OK(MissilePool_ValidateSprites(&sprites)));
    Video_Init(&g_HeapAllocator);
    MissilePool_Init();
    fake_Player = (PLAYER) {};
    // Moves up one pixel a frame: drawn at (19, 100), then at (19, 99).
    CHECK(MissilePool_Add(19, 101, 0, -1, 0));
    MissilePool_UpdateAndRender(0, &sprites);
    CHECK_EQ_INT(Th01Test_Pixel(0, 19, 100), 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 34, 100), 5);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 100), 0);
    memset(g_Video->pages[1], 9, VIDEO_PAGE_SIZE);
    MissilePool_UpdateAndRender(0, &sprites);
    CHECK_EQ_INT(Th01Test_Pixel(0, 16, 100), 9);
    CHECK_EQ_INT(Th01Test_Pixel(0, 63, 115), 9);
    CHECK_EQ_INT(Th01Test_Pixel(0, 64, 115), 0);
    Mem_Free(g_Video->pages[0]);
}
