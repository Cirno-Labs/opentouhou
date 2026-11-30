#include "tests/test.h"
#include "th03/display/video.h"
#include "th03/hud.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    RANDOM random;
    BFNT patterns;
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
    Hud_BeginIntro(mode, 3);
}

static void M_Banner(FIXTURE *const fixture)
{
    for (size_t i = 0; i < 100; i++) {
        Hud_UpdateIntro(&fixture->random);
        Hud_DrawIntro(&fixture->patterns);
        if (Hud_GetIntroView().phase == HUD_INTRO_BANNER) {
            CHECK_EQ_INT(Hud_GetIntroView().frame, 0);
            return;
        }
    }
    CHECK(false);
}

static void M_Frame(FIXTURE *const fixture, const int16_t frame)
{
    while (Hud_GetIntroView().frame < frame) {
        Hud_UpdateIntro(&fixture->random);
    }
}

TEST(slide_update_and_draw_have_separate_state_effects)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    Hud_UpdateIntro(&fixture.random);
    const HUD_INTRO_VIEW before = Hud_GetIntroView();
    CHECK_EQ_INT(before.state, HUD_INTRO_RUNNING);
    CHECK_EQ_INT(before.phase, HUD_INTRO_SLIDE);
    CHECK_EQ_INT(before.particles[0].center.x, -280);
    CHECK_EQ_INT(before.particles[0].center.y, 84);
    CHECK_EQ_INT(before.particles[15].center.x, -160);
    CHECK_EQ_INT(before.particles[15].center.y, 99);
    CHECK_EQ_INT(before.left, 0);
    Hud_DrawIntro(&fixture.patterns);
    CHECK_EQ_INT(Hud_GetIntroView().left, -160);
    Hud_UpdateIntro(&fixture.random);
    CHECK_EQ_INT(Hud_GetIntroView().particles[15].center.x, -152);
    CHECK_EQ_INT(Hud_GetIntroView().left, -160);
    CHECK_EQ_INT(before.particles[15].center.x, -160);
    CHECK_EQ_INT(fixture.random.seed, 1);
    CHECK_EQ_INT(fixture.random.cursor, 255);
    Arena_Free(&fixture.arena);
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
        const int16_t frame = modes[i] == SESSION_STORY ? 56 : 64;
        M_Frame(&fixture, frame);
        CHECK_EQ_INT(Hud_GetIntroView().image, i == 0 ? 0 : 4);
        Video_Clear();
        Hud_DrawIntro(&fixture.patterns);
        CHECK_EQ_INT(Hud_GetIntroView().image, 8);
        CHECK_EQ_INT(Hud_GetIntroView().left, 96);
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
    const int16_t left = Hud_GetIntroView().left;
    M_Frame(&fixture, 57);
    Hud_DrawIntro(&fixture.patterns);
    CHECK_EQ_INT(Hud_GetIntroView().left, left);
    CHECK_EQ_INT(Hud_GetIntroView().image, 0);
    Arena_Free(&fixture.arena);
}

TEST(stars_consume_both_random_streams_in_order_then_stop_one_update_later)
{
    FIXTURE fixture;
    M_Init(&fixture, SESSION_STORY);
    M_Banner(&fixture);
    M_Frame(&fixture, 87);
    CHECK_EQ_INT(Hud_GetIntroView().phase, HUD_INTRO_CREATE_STARS);
    CHECK_EQ_INT(fixture.random.seed, 1);
    Hud_UpdateIntro(&fixture.random);
    const HUD_INTRO_VIEW stars = Hud_GetIntroView();
    CHECK_EQ_INT(stars.phase, HUD_INTRO_MOVE_STARS);
    CHECK_EQ_INT(stars.frame, 0);
    CHECK_EQ_INT(fixture.random.seed, 0x97493301u);
    CHECK_EQ_INT(fixture.random.cursor, 255);
    CHECK_EQ_INT(stars.particles[0].center.x, 0x600);
    CHECK_EQ_INT(stars.particles[0].center.y, 2938);
    CHECK_EQ_INT(stars.particles[0].angle, 7);
    CHECK_EQ_INT(stars.particles[0].turn_early, 1);
    CHECK_EQ_INT(stars.particles[0].turn_late, 1);
    CHECK_EQ_INT(stars.particles[127].center.x, 0x1a00 + 63 * 32);
    CHECK_EQ_INT(stars.particles[127].center.y, 3168);
    CHECK_EQ_INT(stars.particles[127].angle, 237);
    CHECK_EQ_INT(stars.particles[127].turn_early, 2);
    CHECK_EQ_INT(stars.particles[127].turn_late, 0);
    Video_Clear();
    Hud_DrawIntro(&fixture.patterns);
    const size_t at = (2938 / 32) * 640 + 0x600 / 16;
    CHECK_EQ_INT(g_Video->pages[0][at], 15);
    CHECK_EQ_INT(g_Video->pages[0][at + 1], 15);
    for (size_t i = 0; i < 64; i++) {
        Hud_UpdateIntro(&fixture.random);
    }
    CHECK_EQ_INT(Hud_GetIntroView().phase, HUD_INTRO_FINISH);
    CHECK_EQ_INT(Hud_GetIntroView().state, HUD_INTRO_RUNNING);
    Video_Clear();
    Hud_DrawIntro(&fixture.patterns);
    CHECK_EQ_INT(g_Video->pages[0][at], 0);
    Hud_UpdateIntro(&fixture.random);
    CHECK_EQ_INT(Hud_GetIntroView().state, HUD_INTRO_STOPPED);
    CHECK_EQ_INT(fixture.random.seed, 0x97493301u);
    Hud_BeginIntro(SESSION_TWO_PLAYER, 2);
    Hud_UpdateIntro(&fixture.random);
    CHECK_EQ_INT(Hud_GetIntroView().phase, HUD_INTRO_SLIDE);
    CHECK_EQ_INT(Hud_GetIntroView().frame, 0);
    CHECK_EQ_INT(Hud_GetIntroView().image, 4);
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
        Hud_BeginIntro(SESSION_STORY, 0);
        for (uint8_t frame = 0; frame < frames[i]; frame++) {
            Hud_UpdateIntro(&fixture.random);
        }
        CHECK_EQ_INT(Hud_GetIntroView().phase, HUD_INTRO_SLIDE);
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
            CHECK_EQ_INT(Hud_GetIntroView().particles[0].center.x, 111);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 111], 15);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 112], 0);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 142], 15);
            CHECK_EQ_INT(g_Video->pages[0][84 * 640 + 143], 0);
        }
    }
    Arena_Free(&fixture.arena);
}
