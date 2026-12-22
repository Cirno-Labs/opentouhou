#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "th10/anm.h"
#include "th10/game_time.h"
#include "th10/render.h"
#include "th10/screen_effect.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "stg/chain.h"
#include "stg/random.h"

static void M_Setup(void)
{
    Chain_Shutdown();
    Chain_Init();
    GameTime_Resume();
    Random_Seed(1234);
    Anm_EffectRandomSeed(4321);
    Render_SetShake((VEC2) {});
    ScreenEffect_Freeze(false);
    GfxRecorder_Start();
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Chain_Init();
    ScreenEffect_Freeze(false);
    GfxRecorder_Stop();
}

static void M_Run(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Chain_RunCalc();
    }
}

// Draws the effects and returns the alpha of quad index, or -1 for none.
static int M_DrawnAlpha(const int32_t index)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    if (GfxRecorder_QuadCount() <= index) {
        return -1;
    }
    return GfxRecorder_Quad(index)->vertices[0].color.alpha;
}

static float M_ExpectedAxis(const float amount, const uint32_t pick)
{
    switch (pick % 3) {
    case 1:
        return amount;
    case 2:
        return -amount;
    default:
        return 0.0f;
    }
}

// Repeats the pick of the linear shake: the second of two 16-bit values,
// in both halves.
static uint32_t M_ExpectedLinearPick(RANDOM_STATE *const rng)
{
    RandomReference_U16(rng);
    const uint32_t value = RandomReference_U16(rng);
    return value << 16 | value;
}

TEST(a_fade_ends_after_its_duration_and_removes_its_draw_element)
{
    M_Setup();
    ScreenEffect_FadeIn(21, 4, 0xffffff);
    CHECK_EQ_INT(ChainProbe_GetCalc()->next->priority, 14);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->priority, 21);
    for (int i = 0; i < 4; i++) {
        Chain_RunCalc();
        CHECK(ChainProbe_GetCalc()->next != nullptr);
    }
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    M_Teardown();
}

TEST(a_fade_out_runs_at_the_game_speed_and_holds_two_more_frames)
{
    M_Setup();
    GameTime_SlowDown(0.5f);
    ScreenEffect_FadeOut(21, 2, 0);
    M_Run(4);
    // 1.5 of 2 frames.
    CHECK_EQ_INT(M_DrawnAlpha(0), 191);
    M_Run(1);
    CHECK_EQ_INT(M_DrawnAlpha(0), 255);
    M_Run(3);
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    CHECK_EQ_INT(M_DrawnAlpha(0), 255);
    M_Run(1);
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(fades_fill_the_screen_or_the_play_area_with_their_color)
{
    M_Setup();
    ScreenEffect_FadeIn(21, 4, 0x123456);
    ScreenEffect_FadeInPlayArea(21, 4, 0xabcdef);
    ScreenEffect_FadeOutPlayArea(21, 4, 0x654321);
    M_Run(2);
    const RANDOM_STATE before = *g_EffectRandom;
    CHECK_EQ_INT(M_DrawnAlpha(0), 191);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    const GFX_VERTEX *const screen = GfxRecorder_Quad(0)->vertices;
    const GFX_VERTEX *const play_area = GfxRecorder_Quad(1)->vertices;
    const GFX_VERTEX *const play_area_out = GfxRecorder_Quad(2)->vertices;
    CHECK(screen[0].position.x == 0.0f && screen[0].position.y == 0.0f);
    CHECK(screen[2].position.x == 640.0f && screen[2].position.y == 480.0f);
    CHECK_EQ_INT(screen[0].color.red, 0x12);
    CHECK_EQ_INT(screen[0].color.green, 0x34);
    CHECK_EQ_INT(screen[0].color.blue, 0x56);
    CHECK(play_area[0].position.x == 32.0f);
    CHECK(play_area[0].position.y == 16.0f);
    CHECK(play_area[2].position.x == 416.0f);
    CHECK(play_area[2].position.y == 464.0f);
    CHECK_EQ_INT(play_area[0].color.red, 0xab);
    CHECK_EQ_INT(play_area[0].color.alpha, 191);
    CHECK(play_area_out[0].position.x == 32.0f);
    CHECK_EQ_INT(play_area_out[0].color.red, 0x65);
    CHECK_EQ_INT(play_area_out[0].color.alpha, 63);
    CHECK(GfxRecorder_Quad(0)->state.blend == GFX_BLEND_ALPHA);
    CHECK(GfxRecorder_Quad(0)->texture == nullptr);
    CHECK_EQ_INT(g_EffectRandom->generated, before.generated);
    M_Teardown();
}

TEST(a_flash_fades_the_play_area_from_its_alpha)
{
    M_Setup();
    ScreenEffect_Flash(21, 4, 1, COLOR_ARGB(0x80, 0xcf, 0xcf, 0xff));
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), 0x80);
    const GFX_VERTEX *const quad = GfxRecorder_Quad(0)->vertices;
    CHECK(quad[0].position.x == 32.0f && quad[0].position.y == 16.0f);
    CHECK(quad[2].position.x == 416.0f && quad[2].position.y == 464.0f);
    CHECK_EQ_INT(quad[0].color.red, 0xcf);
    CHECK_EQ_INT(quad[0].color.blue, 0xff);
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), 96);
    M_Run(2);
    CHECK_EQ_INT(M_DrawnAlpha(0), 32);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(a_flash_truncates_the_faded_part_before_subtracting)
{
    M_Setup();
    ScreenEffect_Flash(21, 3, 1, COLOR_ARGB(0x50, 0xff, 0xff, 0xff));
    M_Run(2);
    // 80 - trunc(26.67), not trunc(80 - 26.67).
    CHECK_EQ_INT(M_DrawnAlpha(0), 54);
    M_Teardown();
}

TEST(each_flash_after_the_first_starts_a_frame_in)
{
    M_Setup();
    ScreenEffect_Flash(21, 2, 3, COLOR_ARGB(0x80, 0xff, 0xff, 0xff));
    const int expected[6] = { 128, 64, 0, 64, 0, 64 };
    for (int i = 0; i < 6; i++) {
        Chain_RunCalc();
        CHECK_EQ_INT(M_DrawnAlpha(0), expected[i]);
    }
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(a_dim_darkens_to_half_black_and_holds_through_a_freeze)
{
    M_Setup();
    ScreenEffect_DimPlayArea(21, 4);
    M_Run(3);
    CHECK_EQ_INT(M_DrawnAlpha(0), 64);
    CHECK(GfxRecorder_Quad(0)->vertices[0].position.x == 32.0f);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.red, 0);
    ScreenEffect_Freeze(true);
    M_Run(10);
    CHECK_EQ_INT(M_DrawnAlpha(0), 128);
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    M_Teardown();
}

TEST(a_shake_has_no_draw_element)
{
    M_Setup();
    ScreenEffect_Shake(3, 8, 0);
    ScreenEffect_ShakeRamp(4, 1, 1, 1);
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    M_Teardown();
}

// Runs from several seeds, so that some frames shake on each axis.
TEST(a_shake_picks_its_directions_from_the_effect_rng)
{
    M_Setup();
    int moved = 0;
    for (uint16_t seed = 0; seed < 8; seed++) {
        Anm_EffectRandomSeed(seed);
        RANDOM_STATE expected = *g_EffectRandom;
        const RANDOM_STATE game = *g_Random;
        ScreenEffect_Shake(3, 1, 7);
        for (int frame = 1; frame < 3; frame++) {
            Chain_RunCalc();
            const float amount = (float)(7 - 1) * (float)frame / 3.0f + 1.0f;
            const float x =
                M_ExpectedAxis(amount, M_ExpectedLinearPick(&expected));
            const float y =
                M_ExpectedAxis(amount, M_ExpectedLinearPick(&expected));
            moved += x != 0.0f && y != 0.0f;
            CHECK(Render_GetShake().x == x);
            CHECK(Render_GetShake().y == y);
        }
        CHECK_EQ_INT(g_EffectRandom->seed, expected.seed);
        CHECK_EQ_INT(g_EffectRandom->generated, 8);
        CHECK_EQ_INT(g_Random->generated, game.generated);
        const VEC2 last = Render_GetShake();
        Chain_RunCalc();
        CHECK(ChainProbe_GetCalc()->next == nullptr);
        CHECK(Render_GetShake().x == last.x && Render_GetShake().y == last.y);
    }
    CHECK(moved > 0);
    M_Teardown();
}

TEST(a_shake_ramp_holds_without_a_game_until_frozen)
{
    M_Setup();
    ScreenEffect_ShakeRamp(4, 1, 1, 1);
    M_Run(10);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    CHECK(Render_GetShake().x == 0.0f && Render_GetShake().y == 0.0f);
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    ScreenEffect_Freeze(true);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(a_freeze_ends_fades_flashes_and_shakes)
{
    M_Setup();
    ScreenEffect_FadeIn(21, 10, 0);
    ScreenEffect_FadeOut(21, 10, 0);
    ScreenEffect_Flash(21, 10, 2, COLOR_ARGB(0x80, 0, 0, 0));
    ScreenEffect_Shake(10, 4, 4);
    Chain_RunCalc();
    const RANDOM_STATE before = *g_EffectRandom;
    ScreenEffect_Freeze(true);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    CHECK_EQ_INT(g_EffectRandom->generated, before.generated);
    M_Teardown();
}

TEST(effects_started_every_frame_all_run_and_free_with_the_chain)
{
    M_Setup();
    for (int i = 0; i < 8; i++) {
        ScreenEffect_Shake(20, 2, 2);
        ScreenEffect_Dim(21, 4);
        Chain_RunCalc();
    }
    // Each shake draws 4 values a frame: 8 + 7 + ... + 1 shake frames.
    CHECK_EQ_INT(g_EffectRandom->generated, 4 * 36);
    CHECK_EQ_INT(M_DrawnAlpha(7), 0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 8);
    M_Teardown();
}
