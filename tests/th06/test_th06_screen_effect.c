#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/screen_effect.h"
#include "th06/session.h"

#include "stg/chain.h"
#include "stg/random.h"

static void M_Setup(void)
{
    Chain_Shutdown();
    Chain_Init();
    GameTime_Freeze(false);
    Playfield_Reset();
    Session_Reset();
    Random_Seed(1234);
}

static int32_t M_DrawQuads(void)
{
    GfxRecorder_Start();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const int32_t count = GfxRecorder_QuadCount();
    GfxRecorder_Stop();
    return count;
}

static bool M_PlayAreaIsAtRest(void)
{
    const PLAY_RECT *const area = &g_Playfield->area;
    return area->x == 32.0f && area->y == 16.0f && area->width == 384.0f
        && area->height == 448.0f;
}

TEST(a_fade_ends_after_its_duration_and_removes_its_draw_element)
{
    M_Setup();
    ScreenEffect_FadeIn(4, 0xffffff);
    CHECK(M_DrawQuads() > 0);
    for (int i = 0; i < 5; i++) {
        CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    }
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    CHECK_EQ_INT(M_DrawQuads(), 0);
}

TEST(a_shake_has_no_draw_element)
{
    M_Setup();
    ScreenEffect_Shake(3, 8, 0);
    CHECK_EQ_INT(M_DrawQuads(), 0);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
}

TEST(a_shake_moves_the_edges_as_the_rng_picks)
{
    M_Setup();
    RANDOM_STATE expected = *g_Random;
    ScreenEffect_Shake(3, 8, 0);
    for (int frame = 1; frame < 3; frame++) {
        Chain_RunCalc();
        const float shake = (float)frame * (float)(0 - 8) / (float)3 + (float)8;
        const uint32_t horizontal = RandomReference_U32InRange(&expected, 3);
        const uint32_t vertical = RandomReference_U32InRange(&expected, 3);
        const PLAY_RECT *const area = &g_Playfield->area;
        CHECK(area->x == (horizontal == 1 ? 32.0f + shake : 32.0f));
        CHECK(area->width == (horizontal == 0 ? 384.0f : 384.0f - shake));
        CHECK(area->y == (vertical == 1 ? 16.0f + shake : 16.0f));
        CHECK(area->height == (vertical == 0 ? 448.0f : 448.0f - shake));
    }
    CHECK(g_Random->seed == expected.seed);
}

TEST(a_shake_ends_with_the_play_area_at_rest)
{
    M_Setup();
    ScreenEffect_Shake(3, 8, 0);
    Chain_RunCalc();
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    CHECK(M_PlayAreaIsAtRest());
}

TEST(a_shake_holds_still_while_the_game_is_frozen)
{
    M_Setup();
    GameTime_Freeze(true);
    const RANDOM_STATE before = *g_Random;
    ScreenEffect_Shake(2, 8, 0);
    for (int i = 0; i < 5; i++) {
        Chain_RunCalc();
    }
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK(M_PlayAreaIsAtRest());
    CHECK(g_Random->seed == before.seed);
}

TEST(releasing_the_chain_frees_every_effect)
{
    M_Setup();
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 16; i++) {
            ScreenEffect_FadeOut(60, 0);
        }
        Chain_Shutdown();
        Chain_Init();
    }
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
}

TEST(fades_record_the_original_rectangles_and_preceding_calc_alpha)
{
    M_Setup();
    GfxRecorder_Start();
    ScreenEffect_FadeIn(4, 0x123456);
    ScreenEffect_FadeOut(4, 0xabcdef);
    Chain_RunCalc();
    Chain_RunCalc();
    Gfx_BeginTick((GFX_COLOR) {});
    const RANDOM_STATE before = *g_Random;
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_VERTEX *const screen = GfxRecorder_Quad(0)->vertices;
    const GFX_VERTEX *const play_area = GfxRecorder_Quad(1)->vertices;
    CHECK(screen[0].position.x == 0.0f);
    CHECK(screen[0].position.y == 0.0f);
    CHECK(screen[2].position.x == 640.0f);
    CHECK(screen[2].position.y == 480.0f);
    CHECK_EQ_INT(screen[0].color.red, 0x12);
    CHECK_EQ_INT(screen[0].color.green, 0x34);
    CHECK_EQ_INT(screen[0].color.blue, 0x56);
    CHECK_EQ_INT(screen[0].color.alpha, 191);
    CHECK(play_area[0].position.x == 32.0f);
    CHECK(play_area[0].position.y == 16.0f);
    CHECK(play_area[2].position.x == 416.0f);
    CHECK(play_area[2].position.y == 464.0f);
    CHECK_EQ_INT(play_area[0].color.alpha, 63);
    CHECK(GfxRecorder_Quad(0)->state.blend == GFX_BLEND_ALPHA);
    CHECK(GfxRecorder_Quad(0)->state.depth_test == GFX_DEPTH_OFF);
    CHECK(!GfxRecorder_Quad(0)->state.depth_write);
    CHECK(GfxRecorder_Quad(0)->texture == nullptr);
    CHECK_EQ_INT(g_Random->seed, before.seed);
    GfxRecorder_Stop();
    Chain_Shutdown();
}

TEST(title_initialization_holds_the_first_fade_step)
{
    M_Setup();
    GfxRecorder_Start();
    GameTime_SlowDown(0.0f);
    ScreenEffect_FadeIn(4, 0xffffff);
    for (int frame = 0; frame < 3; frame++) {
        Chain_RunCalc();
        Gfx_BeginTick((GFX_COLOR) {});
        Chain_RunDraw();
        Gfx_EndTick();
        CHECK_EQ_INT(
            GfxRecorder_Quad(0)->vertices[0].color.alpha,
            frame < 2 ? 255 : 191);
        GameTime_Resume();
    }
    GfxRecorder_Stop();
    Chain_Shutdown();
}
