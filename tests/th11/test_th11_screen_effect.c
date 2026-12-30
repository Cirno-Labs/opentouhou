#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/screen_effect.h"

#include "core/base/color.h"
#include "core/base/memory.h"

#include <limits.h>
#include <string.h>

static VEC2 m_BeforeBackgroundClear;
static VEC2 m_AfterBackgroundClear;
static VEC2 m_BeforePlayClear;
static VEC2 m_AfterPlayClear;
static uint32_t m_BeforeRng;
static uint32_t m_AfterRng;

static void M_Setup(void)
{
    GfxRecorder_Start();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    GameTime_Resume();
    Random_Seed(1234);
    Random_SeedEffects(4321);
    Render_Reset();
    ScreenEffect_Freeze(false);
    ScreenEffect_SetGameState(false, false, false);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    GfxRecorder_Stop();
}

static void M_Run(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Chain_RunCalc();
    }
}

static int32_t M_Alpha(const int32_t index)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    return index < GfxRecorder_QuadCount()
        ? GfxRecorder_Quad(index)->vertices[0].color.alpha
        : -1;
}

static float M_ExpectedAxis(const float amplitude, RANDOM_STATE *const rng)
{
    switch (RandomState_U32(rng) % 3) {
    case 1:
        return amplitude;
    case 2:
        return -amplitude;
    default:
        return 0;
    }
}

TEST(fade_in_ends_before_advancing_beyond_its_duration)
{
    M_Setup();
    ScreenEffect_FadeIn(21, 4, 0x123456);
    const int32_t expected[] = { 255, 191, 127, 63 };
    for (int32_t i = 0; i < 4; i++) {
        M_Run(1);
        CHECK_EQ_INT(M_Alpha(0), expected[i]);
    }
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    CHECK_EQ_INT(g_Random->generated, 0);
    M_Teardown();
}

TEST(fade_out_uses_fractional_time_and_holds_two_more_frames)
{
    M_Setup();
    GameTime_SlowDown(0.5f);
    ScreenEffect_FadeOut(21, 2, 0);
    M_Run(4);
    CHECK_EQ_INT(M_Alpha(0), 191);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), 255);
    M_Run(3);
    CHECK_EQ_INT(M_Alpha(0), 255);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    M_Teardown();
}

TEST(fades_keep_double_precision_until_truncation)
{
    M_Setup();
    GameTime_SlowDown(66293.0f);
    ScreenEffect_FadeOut(21, 66554, 0);
    ScreenEffect_FadeIn(22, 66554, 0);
    M_Run(2);
    // 66293 * 255 / 66554 is below254; a float product rounds to254.
    CHECK_EQ_INT(M_Alpha(0), 253);
    CHECK_EQ_INT(M_Alpha(1), 1);
    M_Teardown();
}

TEST(fade_out_waits_only_while_an_existing_game_blocks_updates)
{
    M_Setup();
    ScreenEffect_FadeOutPlayArea(21, 4, 0x654321);
    ScreenEffect_SetGameState(true, true, false);
    M_Run(5);
    CHECK_EQ_INT(M_Alpha(0), 0);
    ScreenEffect_SetGameState(true, false, true);
    M_Run(2);
    CHECK_EQ_INT(M_Alpha(0), 63);
    ScreenEffect_SetGameState(false, true, true);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), 127);
    M_Teardown();
}

TEST(draw_order_is_newest_first_at_equal_priority)
{
    M_Setup();
    ScreenEffect_FadeIn(22, 4, 0x123456);
    ScreenEffect_FadeInPlayArea(21, 4, 0xabcdef);
    ScreenEffect_FadeOutPlayArea(21, 4, 0x654321);
    M_Run(2);
    CHECK_EQ_INT(M_Alpha(0), 63);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.red, 0x65);
    CHECK_EQ_INT(GfxRecorder_Quad(1)->vertices[0].color.red, 0xab);
    CHECK_EQ_INT(GfxRecorder_Quad(2)->vertices[0].color.red, 0x12);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 32);
    CHECK(GfxRecorder_Quad(0)->vertices[2].position.x == 416);
    CHECK(GfxRecorder_Quad(0)->vertices[2].position.y == 464);
    CHECK(GfxRecorder_Quad(2)->vertices[0].position.x == 0);
    CHECK(GfxRecorder_Quad(2)->vertices[2].position.x == 640);
    CHECK(GfxRecorder_Quad(2)->vertices[2].position.y == 480);
    M_Teardown();
}

TEST(fades_replace_the_active_viewport_without_changing_the_camera)
{
    M_Setup();
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    const RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    const MAT4 view = Render_GetWorldView()->view;
    const MAT4 projection = Render_GetWorldView()->projection;
    ScreenEffect_FadeIn(21, 4, 0);
    ScreenEffect_FadeOutPlayArea(22, 4, 0);
    M_Run(1);
    M_Alpha(0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 640);
    CHECK(GfxRecorder_Quad(1)->view.scissor_width == 640);
    CHECK(Render_GetDraw()->view.viewport.width == 640);
    CHECK(Render_GetWorldView()->viewport.width == 640);
    CHECK(
        memcmp(
            Render_GetCamera(RENDER_STAGE_PLAY_AREA), &camera, sizeof(camera))
        == 0);
    CHECK(memcmp(&Render_GetWorldView()->view, &view, sizeof(view)) == 0);
    CHECK(
        memcmp(
            &Render_GetWorldView()->projection, &projection, sizeof(projection))
        == 0);
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    CHECK(Render_GetDraw()->view.viewport.width == 384);
    M_Teardown();
}

TEST(play_fades_and_dims_inherit_the_active_viewport)
{
    M_Setup();
    Render_Select(RENDER_STAGE_BACKGROUND);
    ScreenEffect_FadeInPlayArea(21, 4, 0);
    SCREEN_EFFECT *const dim = ScreenEffect_Dim(22, 4);
    M_Run(1);
    M_Alpha(0);
    CHECK(GfxRecorder_Quad(0)->view.scissor_x == 13);
    CHECK(GfxRecorder_Quad(0)->view.scissor_width == 422);
    CHECK(GfxRecorder_Quad(1)->view.scissor_x == 13);
    CHECK(GfxRecorder_Quad(1)->view.scissor_width == 422);
    CHECK(Render_GetDraw()->view.viewport.x == 13);
    ScreenEffect_Destroy(dim);
    M_Teardown();
}

TEST(flash_truncates_the_faded_part_and_restarts_one_frame_in)
{
    M_Setup();
    ScreenEffect_Flash(21, 3, 2, COLOR_ARGB(80, 207, 207, 255));
    const int32_t expected[] = { 80, 54, 27, 0, 54, 27 };
    for (int32_t i = 0; i < 6; i++) {
        M_Run(1);
        CHECK_EQ_INT(M_Alpha(0), expected[i]);
        CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.red, 207);
    }
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    M_Teardown();
}

TEST(dim_holds_through_freeze_and_releases_from_frame_minus_one)
{
    M_Setup();
    SCREEN_EFFECT *const dim = ScreenEffect_DimPlayArea(21, 4);
    M_Run(3);
    CHECK_EQ_INT(M_Alpha(0), 64);
    ScreenEffect_Freeze(true);
    ScreenEffect_SetGameState(true, true, true);
    M_Run(10);
    CHECK_EQ_INT(M_Alpha(0), 128);
    ScreenEffect_EndDim(dim);
    const int32_t expected[] = { 144, 128, 112, 96, 80, 64, 48, 32, 16, 0 };
    for (int32_t i = 0; i < 10; i++) {
        M_Run(1);
        CHECK_EQ_INT(M_Alpha(0), expected[i]);
    }
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    ScreenEffect_EndDim(nullptr);
    ScreenEffect_Destroy(nullptr);
    M_Teardown();
}

TEST(destroy_removes_the_dim_update_and_draw_together)
{
    M_Setup();
    SCREEN_EFFECT *const dim = ScreenEffect_Dim(21, 4);
    M_Run(2);
    CHECK_EQ_INT(M_Alpha(0), 32);
    ScreenEffect_Destroy(dim);
    M_Run(2);
    CHECK_EQ_INT(M_Alpha(0), -1);
    M_Teardown();
}

TEST(simple_shake_uses_two_game_u32_values_and_only_the_background_camera)
{
    M_Setup();
    for (uint16_t seed = 0; seed < 8; seed++) {
        Random_Seed(seed);
        RANDOM_STATE expected = *g_Random;
        const RANDOM_STATE effects = *g_EffectRandom;
        ScreenEffect_Shake(3, 1, 7);
        for (int32_t frame = 1; frame < 3; frame++) {
            M_Run(1);
            const float amplitude = (float)(6 * frame) / 3.0f + 1.0f;
            const float x = M_ExpectedAxis(amplitude, &expected);
            const float y = M_ExpectedAxis(amplitude, &expected);
            const VEC2 actual =
                Render_GetCamera(RENDER_STAGE_BACKGROUND)->origin;
            CHECK(actual.x == x);
            CHECK(actual.y == y);
            CHECK(Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin.x == 0);
            CHECK(Render_GetCamera(RENDER_STAGE_SCREEN)->origin.x == 0);
            CHECK(Render_GetShake().x == 0);
        }
        CHECK_EQ_INT(g_Random->seed, expected.seed);
        CHECK_EQ_INT(g_Random->generated, 8);
        CHECK_EQ_INT(g_EffectRandom->generated, effects.generated);
        M_Run(1);
        CHECK_EQ_INT(g_Random->generated, 8);
        CHECK_EQ_INT(M_Alpha(0), -1);
    }
    M_Teardown();
}

TEST(ramp_waits_for_each_live_game_restriction_then_runs_all_phases)
{
    M_Setup();
    ScreenEffect_ShakeRamp(8, 2, 2, 2);
    M_Run(3);
    ScreenEffect_SetGameState(true, true, false);
    M_Run(3);
    ScreenEffect_SetGameState(true, false, true);
    M_Run(3);
    CHECK_EQ_INT(g_Random->generated, 0);
    RANDOM_STATE expected = *g_Random;
    ScreenEffect_SetGameState(true, false, false);
    const float amplitudes[] = { 4, 8, 8, 8, 4 };
    for (int32_t i = 0; i < 5; i++) {
        M_Run(1);
        const float x = M_ExpectedAxis(amplitudes[i], &expected);
        const float y = M_ExpectedAxis(amplitudes[i], &expected);
        const VEC2 actual = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin;
        CHECK(actual.x == x);
        CHECK(actual.y == y);
        CHECK(Render_GetCamera(RENDER_STAGE_BACKGROUND)->origin.x == 0);
    }
    M_Run(1);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Random->generated, 20);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    M_Teardown();
}

static CHAIN_STATUS M_SnapshotBeforeBackground(void *const arg)
{
    m_BeforeBackgroundClear = Render_GetCamera(RENDER_STAGE_BACKGROUND)->origin;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_SnapshotAfterBackground(void *const arg)
{
    m_AfterBackgroundClear = Render_GetCamera(RENDER_STAGE_BACKGROUND)->origin;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_SnapshotBeforePlay(void *const arg)
{
    m_BeforePlayClear = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_SnapshotAfterPlay(void *const arg)
{
    m_AfterPlayClear = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin;
    return CHAIN_CONTINUE;
}

TEST(real_render_pipeline_clears_the_two_camera_shakes_at_distinct_points)
{
    M_Setup();
    CHECK(Result_Ignore(Render_Register()));
    CHAIN_ELEM before_background;
    CHAIN_ELEM after_background;
    CHAIN_ELEM before_play;
    CHAIN_ELEM after_play;
    Chain_InitElem(&before_background, M_SnapshotBeforeBackground, nullptr);
    Chain_InitElem(&after_background, M_SnapshotAfterBackground, nullptr);
    Chain_InitElem(&before_play, M_SnapshotBeforePlay, nullptr);
    Chain_InitElem(&after_play, M_SnapshotAfterPlay, nullptr);
    CHECK(Result_Ignore(Chain_AddDraw(&before_background, 39)));
    CHECK(Result_Ignore(Chain_AddDraw(&after_background, 41)));
    CHECK(Result_Ignore(Chain_AddDraw(&before_play, 67)));
    CHECK(Result_Ignore(Chain_AddDraw(&after_play, 69)));
    RENDER_CAMERA camera = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    camera.origin = (VEC2) { 17, 19 };
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &camera);
    camera = *Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    camera.origin = (VEC2) { 23, 29 };
    Render_SetCamera(RENDER_STAGE_PLAY_AREA, &camera);
    M_Run(1);
    M_Alpha(0);
    CHECK(m_BeforeBackgroundClear.x == 17 && m_BeforeBackgroundClear.y == 19);
    CHECK(m_AfterBackgroundClear.x == 0 && m_AfterBackgroundClear.y == 0);
    CHECK(m_BeforePlayClear.x == 23 && m_BeforePlayClear.y == 29);
    CHECK(m_AfterPlayClear.x == 0 && m_AfterPlayClear.y == 0);
    M_Teardown();
}

static CHAIN_STATUS M_BeforeCalc(void *const arg)
{
    m_BeforeRng = g_Random->generated;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_AfterCalc(void *const arg)
{
    m_AfterRng = g_Random->generated;
    return CHAIN_CONTINUE;
}

TEST(shake_calculates_at_priority14)
{
    M_Setup();
    CHAIN_ELEM before;
    CHAIN_ELEM after;
    Chain_InitElem(&before, M_BeforeCalc, nullptr);
    Chain_InitElem(&after, M_AfterCalc, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&before, 13)));
    CHECK(Result_Ignore(Chain_AddCalc(&after, 15)));
    ScreenEffect_Shake(4, 3, 3);
    M_Run(1);
    CHECK_EQ_INT(m_BeforeRng, 0);
    CHECK_EQ_INT(m_AfterRng, 4);
    M_Teardown();
}

TEST(freeze_ends_fades_flashes_and_both_shakes_without_more_randomness)
{
    M_Setup();
    ScreenEffect_FadeIn(21, 10, 0);
    ScreenEffect_FadeOut(21, 10, 0);
    ScreenEffect_Flash(21, 10, 2, COLOR_WHITE);
    ScreenEffect_Shake(10, 4, 4);
    ScreenEffect_ShakeRamp(4, 1, 5, 1);
    ScreenEffect_SetGameState(true, false, false);
    M_Run(1);
    const RANDOM_STATE before = *g_Random;
    ScreenEffect_Freeze(true);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    CHECK_EQ_INT(g_Random->generated, before.generated);
    M_Teardown();
}

TEST(paused_auxiliary_cleanup_removes_every_owned_effect_once)
{
    M_Setup();
    for (int32_t i = 0; i < 8; i++) {
        ScreenEffect_FadeIn(21, 30, 0);
        ScreenEffect_Flash(21, 30, 2, COLOR_WHITE);
        ScreenEffect_Dim(21, 30);
        ScreenEffect_Shake(30, 2, 2);
    }
    Chain_SetPaused(true);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    Chain_SetPaused(false);
    M_Run(1);
    CHECK_EQ_INT(g_Random->generated, 0);
    M_Teardown();
}

TEST(zero_negative_and_wrapped_durations_follow_the_source_branches)
{
    M_Setup();
    ScreenEffect_FadeIn(21, 0, 0);
    ScreenEffect_FadeInPlayArea(21, INT_MIN, 0);
    ScreenEffect_FadeOut(21, INT_MAX, 0);
    ScreenEffect_FadeOutPlayArea(21, -2, 0);
    ScreenEffect_Shake(0, INT_MIN, INT_MAX);
    ScreenEffect_ShakeRamp(4, 0, 0, 0);
    ScreenEffect_SetGameState(true, false, false);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    CHECK_EQ_INT(g_Random->generated, 0);
    ScreenEffect_FadeOut(21, 0, 0);
    M_Run(2);
    CHECK_EQ_INT(M_Alpha(0), 0);
    M_Run(1);
    CHECK_EQ_INT(M_Alpha(0), -1);
    M_Teardown();
}
