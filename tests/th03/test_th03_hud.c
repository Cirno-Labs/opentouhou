#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/video.h"
#include "th03/hud.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    RANDOM random;
    BFNT patterns;
    int16_t banner_frame;
} FIXTURE;

static void M_Init(FIXTURE *const fixture, const SESSION_MODE mode)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "TH03 HUD test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Video_SetMode(VIDEO_200_LINES);
    fixture->patterns =
        (BFNT) { .width = 32, .height = 16, .count = 22, .bits_per_pixel = 4 };
    uint8_t *const pixels = Arena_Alloc(&fixture->arena, 22 * 32 * 16);
    for (size_t i = 0; i < 22; i++) {
        memset(pixels + i * 32 * 16, (int)(i % 15 + 1), 32 * 16);
    }
    fixture->patterns.pixels = pixels;
    Random_Init(&fixture->random, 1);
    for (size_t i = 0; i < 256; i++) {
        fixture->random.bytes[i] = (uint8_t)(i * 13 + 7);
    }
    fixture->random.cursor = 255;
    Hud_Init();
    Hud_BeginRound(mode, 3);
}

void Audio_PlayEffect(const int16_t sound)
{
}

void Audio_ResetEffects(void)
{
}

void Audio_UpdateEffects(void)
{
}

static void M_Banner(FIXTURE *const fixture)
{
    for (size_t i = 0; i < 69; i++) {
        Hud_UpdateIntro(&fixture->random);
        Hud_DrawIntro(&fixture->patterns);
    }
    CHECK(Hud_IsIntroActive());
    fixture->banner_frame = 0;
}

static void M_Frame(FIXTURE *const fixture, const int16_t frame)
{
    while (fixture->banner_frame < frame) {
        Hud_UpdateIntro(&fixture->random);
        fixture->banner_frame++;
    }
}

TEST(
    slide_drawing_captures_the_later_banner_position_without_advancing_randomness)
{
    for (size_t drawn = 0; drawn < 2; drawn++) {
        FIXTURE fixture;
        M_Init(&fixture, SESSION_STORY);
        for (size_t i = 0; i < 69; i++) {
            Hud_UpdateIntro(&fixture.random);
            if (drawn != 0) {
                Hud_DrawIntro(&fixture.patterns);
            }
        }
        Video_Clear();
        Hud_DrawIntro(&fixture.patterns);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640], drawn != 0 ? 0 : 1);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 64], drawn != 0 ? 1 : 3);
        CHECK_EQ_INT(fixture.random.seed, 1);
        CHECK_EQ_INT(fixture.random.cursor, 255);
        Arena_Free(&fixture.arena);
    }
}

TEST(story_and_versus_switch_to_start_before_drawing_that_frame)
{
    static const SESSION_MODE modes[] = { SESSION_STORY, SESSION_TWO_PLAYER };
    for (size_t i = 0; i < 2; i++) {
        FIXTURE fixture;
        M_Init(&fixture, modes[i]);
        M_Banner(&fixture);
        M_Frame(&fixture, 23);
        Video_Clear();
        Hud_DrawIntro(&fixture.patterns);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 208], 0);
        M_Frame(&fixture, 24);
        Hud_DrawIntro(&fixture.patterns);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 208], 1);
        M_Frame(&fixture, modes[i] == SESSION_STORY ? 56 : 64);
        Video_Clear();
        Hud_DrawIntro(&fixture.patterns);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 96], 9);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 416], 9);
        CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 208], 12);
        CHECK_EQ_INT(fixture.random.seed, 1);
        Arena_Free(&fixture.arena);
    }
}

TEST(skipping_the_banner_switch_does_not_replay_its_mutation_later)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    M_Banner(&fixture);
    M_Frame(&fixture, 57);
    Video_Clear();
    Hud_DrawIntro(&fixture.patterns);
    CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 64], 1);
    CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 96], 2);
    Arena_Free(&fixture.arena);
}

TEST(
    stars_consume_both_random_streams_and_finish_one_update_after_the_last_draw)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    M_Banner(&fixture);
    M_Frame(&fixture, 87);
    CHECK_EQ_INT(fixture.random.seed, 1);
    Hud_UpdateIntro(&fixture.random);
    CHECK_EQ_INT(fixture.random.seed, 0x97493301u);
    CHECK_EQ_INT(fixture.random.cursor, 255);
    Video_Clear();
    Hud_DrawIntro(&fixture.patterns);
    const size_t at = (2938 / 32) * 640 + 0x600 / 16;
    CHECK_EQ_INT(g_Video->pages[0][at], 15);
    CHECK_EQ_INT(g_Video->pages[0][at + 1], 15);
    for (size_t i = 0; i < 64; i++) {
        Hud_UpdateIntro(&fixture.random);
    }
    CHECK(Hud_IsIntroActive());
    Video_Clear();
    Hud_DrawIntro(&fixture.patterns);
    CHECK_EQ_INT(g_Video->pages[0][at], 0);
    Hud_UpdateIntro(&fixture.random);
    CHECK(!Hud_IsIntroActive());
    CHECK_EQ_INT(fixture.random.seed, 0x97493301u);
    Hud_BeginRound(SESSION_TWO_PLAYER, 2);
    Hud_UpdateIntro(&fixture.random);
    CHECK(Hud_IsIntroActive());
    CHECK_EQ_INT(fixture.random.seed, 0x97493301u);
    Arena_Free(&fixture.arena);
}

TEST(slide_masks_use_the_red_plane_row_and_original_byte_clipping)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    uint8_t *const pixels = Arena_AllocZ(&fixture.arena, 22 * 32 * 16);
    fixture.patterns.pixels = pixels;
    pixels[(2 * 16 + 15) * 32 + 23] = 2;
    pixels[(2 * 16 + 15) * 32 + 24] = 2;
    pixels[(3 * 16 + 15) * 32] = 2;
    pixels[15 * 32 + 24] = 2;
    pixels[15 * 32 + 25] = 1;
    pixels[0] = 2;
    pixels[1] = 1;
    pixels[31] = 2;
    static const uint8_t frames[] = { 10, 18, 50 };
    for (size_t i = 0; i < 3; i++) {
        Hud_Init();
        Hud_BeginRound(SESSION_STORY, 0);
        for (uint8_t frame = 0; frame < frames[i]; frame++) {
            Hud_UpdateIntro(&fixture.random);
        }
        Video_Clear();
        Hud_DrawIntro(&fixture.patterns);
        if (i == 0) {
            CHECK_EQ_INT(g_Video->pages[0][99 * 640 + 623], 15);
            CHECK_EQ_INT(g_Video->pages[0][99 * 640 + 624], 0);
            CHECK_EQ_INT(g_Video->pages[0][99 * 640 + 632], 0);
        } else if (i == 1) {
            CHECK_EQ_INT(g_Video->pages[0][99 * 640], 15);
            CHECK_EQ_INT(g_Video->pages[0][99 * 640 + 1], 0);
            CHECK_EQ_INT(g_Video->pages[0][98 * 640], 0);
        } else {
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 111], 15);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 112], 0);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 142], 15);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 143], 0);
        }
    }
    Arena_Free(&fixture.arena);
}
