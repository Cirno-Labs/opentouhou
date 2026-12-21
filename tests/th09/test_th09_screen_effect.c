#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "th09/anm.h"
#include "th09/game_time.h"
#include "th09/playfield.h"
#include "th09/screen_effect.h"

#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/random.h"

static void M_Setup(void)
{
    Chain_Shutdown();
    Chain_Init();
    Playfield_Reset();
    GameTime_Resume();
    Random_Seed(1234);
    GfxRecorder_Start();
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Chain_Init();
    GfxRecorder_Stop();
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

static float M_ExpectedAxis(RANDOM_STATE *const rng, const float shake)
{
    switch (RandomReference_U32InRange(rng, 3)) {
    case 1:
        return shake;
    case 2:
        return -shake;
    default:
        return 0.0f;
    }
}

TEST(a_fade_ends_after_its_duration_and_removes_its_draw_element)
{
    M_Setup();
    ScreenEffect_FadeIn(4, 0xffffff);
    CHECK(ChainProbe_GetDraw()->next != nullptr);
    CHECK_EQ_INT(ChainProbe_GetCalc()->next->priority, 3);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->priority, 0x23);
    for (int i = 0; i < 4; i++) {
        Chain_RunCalc();
        CHECK(ChainProbe_GetCalc()->next != nullptr);
    }
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    M_Teardown();
}

TEST(the_dialogue_fade_holds_white_until_finished)
{
    M_Setup();
    ScreenEffect_StartDialogueFade();
    for (int32_t i = 0; i <= 320; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(0), 255);
    const GFX_COLOR color = GfxRecorder_Quad(0)->vertices[0].color;
    CHECK_EQ_INT(color.red, 255);
    CHECK_EQ_INT(color.green, 255);
    CHECK_EQ_INT(color.blue, 255);
    ScreenEffect_EndDialogueFade();
    for (int32_t i = 0; i <= 8; i++) {
        Chain_RunCalc();
        CHECK_EQ_INT(M_DrawnAlpha(0), (0x80 - i * 255 / 8) & 0xff);
        // A second finish does not restart the fade.
        ScreenEffect_EndDialogueFade();
    }
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), -1);
    M_Teardown();
}

TEST(only_the_last_dialogue_fade_is_remembered)
{
    M_Setup();
    ScreenEffect_StartDialogueFade();
    ScreenEffect_StartDialogueFade();
    ScreenEffect_EndDialogueFade();
    for (int32_t i = 0; i < 10; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(1), -1);
    CHECK(GfxRecorder_QuadCount() == 1);
    // The earlier fade keeps running after the last one ended.
    CHECK_EQ_INT(M_DrawnAlpha(0), 7);
    M_Teardown();
}

TEST(deleting_the_dialogue_fade_clears_its_remembered_pointer)
{
    M_Setup();
    ScreenEffect_StartDialogueFade();
    Chain_Shutdown();
    Chain_Init();
    ScreenEffect_EndDialogueFade();
    ScreenEffect_StartDialogueFade();
    ScreenEffect_EndDialogueFade();
    for (int32_t i = 0; i < 10; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(0), -1);
    M_Teardown();
}

TEST(a_fade_runs_at_the_game_speed)
{
    M_Setup();
    GameTime_SlowDown(0.5f);
    ScreenEffect_FadeOutScreen(2, 0);
    for (int i = 0; i < 4; i++) {
        Chain_RunCalc();
    }
    // 1.5 of 2 frames.
    CHECK_EQ_INT(M_DrawnAlpha(0), 191);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}

TEST(fades_cover_the_screen_in_their_color)
{
    M_Setup();
    ScreenEffect_FadeIn(4, 0x123456);
    ScreenEffect_FadeOutScreen(4, 0x654321);
    Chain_RunCalc();
    Chain_RunCalc();
    const RANDOM_STATE before = *g_Random;
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    const GFX_VERTEX *const screen = GfxRecorder_Quad(0)->vertices;
    const GFX_VERTEX *const screen_out = GfxRecorder_Quad(1)->vertices;
    CHECK(screen[0].position.x == 0.0f);
    CHECK(screen[0].position.y == 0.0f);
    CHECK(screen[2].position.x == 640.0f);
    CHECK(screen[2].position.y == 480.0f);
    CHECK_EQ_INT(screen[0].color.red, 0x12);
    CHECK_EQ_INT(screen[0].color.green, 0x34);
    CHECK_EQ_INT(screen[0].color.blue, 0x56);
    CHECK_EQ_INT(screen[0].color.alpha, 191);
    CHECK(screen_out[2].position.x == 640.0f);
    CHECK_EQ_INT(screen_out[0].color.red, 0x65);
    CHECK_EQ_INT(screen_out[0].color.alpha, 63);
    CHECK(GfxRecorder_Quad(0)->state.blend == GFX_BLEND_ALPHA);
    CHECK(GfxRecorder_Quad(0)->texture == nullptr);
    CHECK_EQ_INT(g_Random->seed, before.seed);
    M_Teardown();
}

TEST(a_shake_has_no_draw_element)
{
    M_Setup();
    ScreenEffect_Shake(SIDE_P1, 3, 8, 0);
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    M_Teardown();
}

// Runs from several seeds, so that some frames shake on each axis.
TEST(a_shake_moves_its_side_as_the_rng_picks)
{
    M_Setup();
    int moved = 0;
    for (uint16_t seed = 0; seed < 8; seed++) {
        Random_Seed(seed);
        RANDOM_STATE expected = *g_Random;
        ScreenEffect_Shake(SIDE_P2, 3, 0, 5);
        for (int frame = 1; frame < 3; frame++) {
            Chain_RunCalc();
            // At frame 1, 1.6666666 rather than the 1.6666667 of 5 * (1 / 3).
            const float shake = (float)(5 - 0) * (float)frame / (float)3;
            const float x = M_ExpectedAxis(&expected, shake);
            const float y = M_ExpectedAxis(&expected, shake);
            moved += x != 0.0f && y != 0.0f;
            CHECK(g_Playfield->shakes[SIDE_P2].x == x);
            CHECK(g_Playfield->shakes[SIDE_P2].y == y);
            CHECK(g_Playfield->shakes[SIDE_P1].x == 0.0f);
            CHECK(g_Playfield->shakes[SIDE_P1].y == 0.0f);
        }
        CHECK(g_Random->seed == expected.seed);
        Chain_RunCalc();
        CHECK(ChainProbe_GetCalc()->next == nullptr);
    }
    CHECK(moved > 0);
    M_Teardown();
}

TEST(a_shake_ends_and_leaves_its_last_offset)
{
    M_Setup();
    int moved = 0;
    for (uint16_t seed = 0; seed < 8; seed++) {
        Random_Seed(seed);
        Playfield_Reset();
        ScreenEffect_Shake(SIDE_P1, 3, 8, 0);
        Chain_RunCalc();
        Chain_RunCalc();
        const VEC2 last = g_Playfield->shakes[SIDE_P1];
        const RANDOM_STATE drawn = *g_Random;
        moved += last.x != 0.0f || last.y != 0.0f;
        Chain_RunCalc();
        CHECK(ChainProbe_GetCalc()->next == nullptr);
        CHECK(g_Random->seed == drawn.seed);
        CHECK(g_Playfield->shakes[SIDE_P1].x == last.x);
        CHECK(g_Playfield->shakes[SIDE_P1].y == last.y);
    }
    CHECK(moved > 0);
    M_Teardown();
}

TEST(stop_for_ends_fade_outs_and_shakes_but_not_fade_ins)
{
    M_Setup();
    ScreenEffect_FadeIn(60, 0);
    ScreenEffect_FadeOutScreen(60, 0);
    ScreenEffect_Shake(SIDE_P1, 60, 4, 0);
    ScreenEffect_StopFor(2);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    CHECK(ChainProbe_GetCalc()->next->next == nullptr);
    ScreenEffect_CountFrame();
    ScreenEffect_Shake(SIDE_P1, 60, 4, 0);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next->next == nullptr);
    ScreenEffect_CountFrame();
    ScreenEffect_CountFrame();
    ScreenEffect_Shake(SIDE_P1, 60, 4, 0);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next->next != nullptr);
    M_Teardown();
}

TEST(the_loading_fade_darkens_below_everything_until_it_ends)
{
    M_Setup();
    ScreenEffect_StartLoadingFade(false);
    ScreenEffect_StartLoadingFade(false);
    CHECK(ChainProbe_GetCalc()->next->next == nullptr);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->priority, 1);
    for (int i = 0; i < 31; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(0), 127);
    const GFX_VERTEX *const quad = GfxRecorder_Quad(0)->vertices;
    CHECK(quad[2].position.x == 640.0f && quad[2].position.y == 480.0f);
    for (int i = 0; i < 60; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(0), 255);
    ScreenEffect_EndLoadingFade();
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), 128);
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(0), 97);
    for (int i = 0; i < 4; i++) {
        Chain_RunCalc();
    }
    // 0x80 - 159 wraps to 0xe1.
    CHECK_EQ_INT(M_DrawnAlpha(0), 0xe1);
    for (int i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_DrawnAlpha(0), 0x81);
    Chain_RunCalc();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    ScreenEffect_StartLoadingFade(false);
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    M_Teardown();
}

TEST(the_loading_fade_of_the_play_areas_covers_both)
{
    M_Setup();
    ScreenEffect_StartLoadingFade(true);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(M_DrawnAlpha(1), 4);
    const GFX_VERTEX *const p1 = GfxRecorder_Quad(0)->vertices;
    const GFX_VERTEX *const p2 = GfxRecorder_Quad(1)->vertices;
    CHECK(p1[0].position.x == 16.0f && p1[0].position.y == 16.0f);
    CHECK(p1[2].position.x == 304.0f && p1[2].position.y == 464.0f);
    CHECK(p2[0].position.x == 336.0f);
    CHECK(p2[2].position.x == 624.0f);
    M_Teardown();
}

TEST(shakes_started_every_frame_all_run)
{
    M_Setup();
    for (int i = 0; i < 120; i++) {
        ScreenEffect_Shake(SIDE_P1, 240, 4, 1);
        Chain_RunCalc();
    }
    int count = 0;
    for (const CHAIN_ELEM *elem = ChainProbe_GetCalc()->next; elem != nullptr;
         elem = elem->next) {
        count++;
    }
    CHECK_EQ_INT(count, 120);
    M_Teardown();
}

TEST(releasing_the_chain_frees_every_effect)
{
    M_Setup();
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 32; i++) {
            ScreenEffect_FadeIn(60, 0);
        }
        Chain_Shutdown();
        Chain_Init();
    }
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    M_Teardown();
}
